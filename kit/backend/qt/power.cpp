#include "power.hpp"
#include "maintenance.hpp"
#include "settingsrows.hpp"
#include <cmath>

namespace DK {
namespace {
QString value(const QDir &dir, const QString &key) {
    QFile file(dir.filePath(key));
    return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readLine(160)).trimmed() : QString();
}

double number(const QDir &dir, const QString &key, bool absolute = false) {
    bool ok = false;
    double n = value(dir, key).toLongLong(&ok);
    if (!ok)
        return -1;
    return absolute ? std::abs(n) : n;
}
QString describe(const BatteryReading &b) {
    const auto state = b.state == "Discharging"    ? tr2("On battery", "على البطارية")
                       : b.state == "Charging"     ? tr2("Charging", "جارٍ الشحن")
                       : b.state == "Full"         ? tr2("Fully charged", "مكتملة الشحن")
                       : b.state == "Not charging" ? tr2("Not charging", "متوقّف عن الشحن")
                                                   : tr2("Battery", "البطارية");
    QStringList parts{state};
    if (b.percent >= 0)
        parts << QLocale().toString(b.percent) + "%";
    if (b.wattHours >= 0)
        parts << QLocale().toString(b.wattHours, 'f', 2) + tr2(" Wh", " واط ساعة");
    if (b.watts >= 0)
        parts << QLocale().toString(b.watts, 'f', 2) + tr2(" W", " واط");
    if (b.state == "Discharging" && b.watts > 0 && b.wattHours > 0) {
        double mins = 60.0 * b.wattHours / b.watts;
        if (mins >= 1 && mins <= 7 * 1440) {
            int rounded = qRound(mins);
            parts << tr2("About %1 h %2 min left", "متبقٍ نحو %1 س و%2 د")
                         .arg(QLocale().toString(rounded / 60), QLocale().toString(rounded % 60));
        }
    }
    return parts.join("   ·   ");
}

struct PowerPanel final : QObject {
    Frame *owner;
    QLabel *battery = label(""), *alarm = label(""), *result = label("");
    QSpinBox *minutes = new QSpinBox;
    QPushButton *schedule, *cancel;
    QTimer refresh;
    bool busy = false;
    bool supported = false;
    int request = 0;

    explicit PowerPanel(Frame *frame, QBoxLayout *page) : QObject(frame), owner(frame) {
        auto power = panel(page);
        battery->setObjectName("batteryReading");
        battery->setTextInteractionFlags(Qt::TextSelectableByMouse);
        power->addWidget(battery);
        divider(power);
        auto row = new QHBoxLayout;
        auto title = label(tr2("Wake in", "الإيقاظ بعد"));
        title->setBuddy(minutes);
        row->addWidget(title);
        minutes->setRange(1, 1440);
        minutes->setValue(30);
        minutes->setObjectName("wakeMinutes");
        minutes->setSuffix(tr2(" min", " دقيقة"));
        minutes->setAccessibleName(tr2("Minutes until wake", "عدد الدقائق حتى الإيقاظ"));
        row->addWidget(minutes);
        row->addStretch();
        schedule = push(row, tr2("Set timer", "ضبط المؤقّت"), [this] { change(minutes->value()); });
        cancel = push(row, tr2("Cancel timer", "إلغاء المؤقّت"), [this] { change(0); });
        schedule->setObjectName("scheduleWake");
        cancel->setObjectName("cancelWake");
        controls(false, false);
        power->addLayout(row);
        alarm->setObjectName("wakeStatus");
        power->addWidget(alarm);
        result->hide();
        power->addWidget(result);
        refresh.setInterval(5000);
        connect(&refresh, &QTimer::timeout, this, [this] {
            if (alarm->isVisible() && !busy)
                update();
        });
        refresh.start();
    }
    void controls(bool active, bool ready) {
        const bool canSet = ready && !busy && !active && supported;
        schedule->setEnabled(canSet);
        minutes->setEnabled(canSet);
        cancel->setEnabled(ready && !busy && active);
    }
    void change(int duration) {
        if (busy)
            return;
        ++request;
        busy = true;
        controls(false, false);
        result->show();
        setWakeTimer(owner, result, duration, [this](bool ok) {
            busy = false;
            result->setVisible(!ok);
            update();
        });
    }
    void update() {
        if (busy)
            return;
        QStringList readings;
        auto cells = batteryReadings("/sys/class/power_supply");
        for (const auto &b : cells)
            readings << (cells.size() > 1 ? b.name + "  " : QString()) + describe(b);
        battery->setText(readings.isEmpty()
                             ? tr2("No system battery detected.", "لم تُكتشف بطارية للنظام.")
                             : readings.join('\n'));
        QDir rtc("/sys/class/rtc");
        supported = false;
        for (const auto &dev : rtc.entryList({"rtc[0-9]*"}, QDir::Dirs))
            supported |= QFileInfo::exists(rtc.filePath(dev + "/wakealarm"));
        const int current = ++request;
        auto message = QDBusMessage::createMethodCall(
            "org.freedesktop.systemd1", "/org/freedesktop/systemd1/unit/dana_2dwake_2etimer",
            "org.freedesktop.DBus.Properties", "Get");
        message << "org.freedesktop.systemd1.Timer" << "NextElapseUSecRealtime";
        auto call =
            new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(message, 2500), this);
        connect(call, &QDBusPendingCallWatcher::finished, this, [this, current, call] {
            call->deleteLater();
            if (current != request)
                return;
            QDBusPendingReply<QDBusVariant> answer = *call;
            const auto error = answer.error().name();
            if (answer.isError() && error != "org.freedesktop.DBus.Error.UnknownObject" &&
                error != "org.freedesktop.systemd1.NoSuchUnit") {
                controls(false, false);
                alarm->setText(tr2("Wake timer service unavailable.", "خدمة مؤقّت الإيقاظ غير متاحة."));
                return;
            }
            auto usec = answer.isError() ? 0ULL : answer.value().variant().toULongLong();
            bool active = usec > 0 && usec < (quint64(1) << 63);
            controls(active, true);
            if (active) {
                auto at = QDateTime::fromMSecsSinceEpoch(usec / 1000);
                alarm->setText(tr2("Wake once at %1. The screen stays locked.",
                                   "الإيقاظ مرة واحدة في %1. تبقى الشاشة مقفلة.")
                                   .arg(QLocale().toString(at, QLocale::ShortFormat)));
            } else if (supported && value(QDir("/sys/class/dmi/id"), "sys_vendor") == "QEMU" &&
                       value(QDir("/sys/power"), "mem_sleep").contains("[s2idle]")) {
                const bool bridge = QFileInfo::exists("/sys/module/dana_rtc") ||
                    (!QFileInfo::exists("/sys/firmware/acpi/tables/HPET") &&
                     QFileInfo::exists("/usr/lib/danaos/rtc/" + QSysInfo::kernelVersion() + "/dana_rtc.ko"));
                alarm->setText(bridge
                    ? tr2("Light sleep. Set the timer before sleeping. The screen stays locked.",
                          "السكون الخفيف. اضبط المؤقّت قبل السكون. تبقى الشاشة مقفلة.")
                    : tr2("Timed wake needs the DanaOS power lab or deep sleep in this VM.",
                          "يتطلب الإيقاظ بالمؤقّت محاكي طاقة دانة أو السكون العميق هنا."));
            } else {
                alarm->setText(
                    !supported
                        ? tr2("No wake alarm is available.", "لا يدعم الجهاز مؤقّت الإيقاظ.")
                        : tr2("Set the timer, then put the computer to sleep. Restarting clears it.",
                              "اضبط المؤقّت ثم علّق الجهاز. تلغي إعادة التشغيل المؤقّت."));
            }
        });
    }
};
} // namespace

QList<BatteryReading> batteryReadings(const QString &root) {
    QDir supply(root);
    QList<BatteryReading> readings;
    for (const auto &name : supply.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        QDir dir(supply.filePath(name));
        if (value(dir, "type") != "Battery" || value(dir, "scope") == "Device" ||
            value(dir, "present") == "0")
            continue;
        BatteryReading b{name, value(dir, "status")};
        auto cap = number(dir, "capacity");
        auto energy = number(dir, "energy_now"), full = number(dir, "energy_full");
        auto power = number(dir, "power_now", true);
        auto voltage = number(dir, "voltage_now");
        auto charge = number(dir, "charge_now");
        auto current = number(dir, "current_now", true);
        if (energy >= 0)
            b.wattHours = energy / 1e6;
        else if (charge >= 0 && voltage > 0)
            b.wattHours = charge * voltage / 1e12;
        if (power >= 0)
            b.watts = power / 1e6;
        else if (current >= 0 && voltage > 0)
            b.watts = current * voltage / 1e12;
        if (cap >= 0 && cap <= 100)
            b.percent = int(cap);
        else {
            if (energy < 0 || full <= 0) {
                energy = charge;
                full = number(dir, "charge_full");
            }
            if (full > 0 && energy >= 0 && energy <= full)
                b.percent = qRound(100.0 * energy / full);
        }
        readings.append(b);
    }
    return readings;
}
std::function<void()> powerPanel(Frame *owner, QBoxLayout *page) {
    auto panel = new PowerPanel(owner, page);
    return [panel] { panel->update(); };
}
} // namespace DK
