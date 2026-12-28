#include "wireless.hpp"
#include "maintenance.hpp"
#include "settingsrows.hpp"
#include <QHash>

namespace DK {
namespace {
QString sysValue(const QString &name) {
    QFile file(name);
    return file.open(QFile::ReadOnly) ? QString::fromLatin1(file.readLine(256)).trimmed() : QString();
}
QString driver(const QString &path) {
    return QFileInfo(QFileInfo(path + "/driver").symLinkTarget()).fileName();
}
QStringList wirelessDevices() {
    QStringList result;
    QDir adapters("/sys/class/net");
    for (const auto &dev : adapters.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        auto path = adapters.filePath(dev);
        if (QFileInfo(path + "/phy80211").isDir() || QFileInfo(path + "/wireless").isDir()) {
            auto name = driver(path + "/device");
            result << (name.isEmpty() ? dev : dev + "  ·  " + name);
        }
    }
    return result;
}
QStringList scanFields(QString row) {
    QStringList fields{QString()};
    bool escaped = false;
    for (auto c : row) {
        if (escaped) {
            fields.last() += c;
            escaped = false;
        } else if (c == '\\')
            escaped = true;
        else if (c == ':')
            fields.append(QString());
        else
            fields.last() += c;
    }
    static const QRegularExpression mac("^(?:[a-fA-F0-9]{2}:){5}[a-fA-F0-9]{2}$");
    if (escaped || fields.size() != 5 || !mac.match(fields[1]).hasMatch())
        return {};
    return fields;
}
class Wireless final : public QObject {
    Frame *owner;
    QListWidget *networks = new QListWidget;
    QLabel *status = label(""), *adapters = label(""), *action = label("");
    QPushButton *join, *hidden, *scan, *on, *off;
    bool busy = false, polling = false;
    int generation = 0;
    QString previous;
    void controls() {
        const auto selected = networks->currentItem();
        join->setEnabled(!busy && selected && selected->flags().testFlag(Qt::ItemIsEnabled));
        for (auto b : {scan, on, off, hidden})
            b->setEnabled(!busy);
    }
    void working(bool start) {
        ++generation;
        polling = false;
        busy = start;
        controls();
        if (start) {
            action->clear();
            action->hide();
        }
    }
    void feedback(const QString &message) {
        action->setText(message);
        action->setVisible(!message.isEmpty());
    }
    void populate(const QString &out) {
        if (out == previous && !out.isEmpty())
            return;
        const auto old = networks->currentItem();
        const auto selected = old ? old->data(Qt::UserRole).toString() : QString();
        auto scroll = networks->verticalScrollBar()->value();
        QSignalBlocker block(networks);
        networks->clear();
        previous = out;
        QString current;
        QList<QStringList> rows;
        QHash<QString, qsizetype> indexByAddress;
        // After a directed scan or resume the same AP can have stale records.
        // Keep the connected record even if an older one reports a better signal.
        auto rank = [](const QStringList &fields) {
            return (fields[0] == "*" ? 1000 : 0) + (!fields[4].isEmpty() ? 200 : 0) +
                   qBound(0, fields[2].toInt(), 100);
        };
        for (const auto &row : out.split('\n')) {
            auto fields = scanFields(row);
            if (fields.isEmpty())
                continue;
            fields[1] = fields[1].toUpper();
            const auto index = indexByAddress.value(fields[1], -1);
            if (index < 0) {
                indexByAddress.insert(fields[1], rows.size());
                rows.append(fields);
            } else if (rank(fields) > rank(rows.at(index))) {
                rows[index] = fields;
            }
        }
        for (const auto &fields : std::as_const(rows)) {
            const bool active = fields[0] == "*";
            const auto name = fields[4].isEmpty() ? tr2("Hidden network", "شبكة مخفية") : fields[4];
            auto item = new QListWidgetItem((active ? QString("✓   ") : QString()) + name + "     " +
                                                fields[2] + "%     " + fields[3],
                                            networks);
            item->setData(Qt::UserRole, fields[1]);
            item->setData(Qt::UserRole + 1, fields[3]);
            item->setData(Qt::UserRole + 2, fields[4]);
            item->setToolTip(fields[1]);
            if (active)
                current = name;
            if (active || fields[4].isEmpty())
                item->setFlags(item->flags() & ~Qt::ItemIsEnabled);
            else if (fields[1] == selected)
                networks->setCurrentItem(item);
        }
        networks->verticalScrollBar()->setValue(scroll);
        if (networks->count())
            status->setText(current.isEmpty()
                                ? tr2("Select a network to connect.", "اختر شبكة للاتصال بها.")
                                : tr2("Connected to ", "متصل بشبكة ") + current);
        controls();
    }
    void request(bool rescan) {
        if (busy || (polling && !rescan))
            return;
        const int id = ++generation;
        polling = true;
        if (rescan) {
            feedback({});
            if (!networks->count())
                status->setText(tr2("Scanning…", "جارٍ البحث…"));
        }
        auto devices = wirelessDevices();
        adapters->setText(devices.join("     "));
        adapters->setVisible(!devices.isEmpty());
        // Background checks use the NetworkManager cache, never an active radio scan.
        auto scratch = new QLabel(owner);
        scratch->hide();
        run(owner, "nmcli",
            {"-t", "--escape", "yes", "-f", "IN-USE,BSSID,SIGNAL,SECURITY,SSID", "device", "wifi",
             "list", "--rescan", rescan ? "yes" : "no"},
            scratch, [=, this](bool ok, QString out) {
                scratch->deleteLater();
                if (id != generation)
                    return;
                polling = false;
                if (QApplication::activeModalWidget())
                    return;
                populate(ok ? out : QString());
                if (networks->count())
                    return;
                auto probe = new QLabel(owner);
                probe->hide();
                polling = true;
                run(owner, "nmcli", {"-t", "-f", "WIFI-HW,WIFI", "general"}, probe,
                    [=, this](bool service, QString state) {
                        probe->deleteLater();
                        if (id != generation)
                            return;
                        polling = false;
                        auto fields = state.split(':');
                        status->setText(
                            !service ? tr2("Network service unavailable", "خدمة الشبكة غير متاحة")
                            : fields.value(0) == "missing"
                                ? tr2("No Wi-Fi adapter detected. Check System Report → Drivers.",
                                      "لم يُكتشف كرت واي فاي. راجع التعريفات في تقرير النظام.")
                            : fields.value(0) == "disabled"
                                ? tr2("Wi-Fi is blocked by a hardware switch.",
                                      "شغّل الاتصال اللاسلكي من مفتاح الجهاز.")
                            : fields.value(1) == "disabled" ? tr2("Wi-Fi is off.", "الواي فاي متوقف.")
                            : !ok ? tr2("Could not scan. Try again.", "تعذّر البحث. أعد المحاولة.")
                                  : tr2("No wireless networks detected.", "لم تُكتشف شبكات لاسلكية."));
                    });
            });
    }
    void power(bool active) {
        working(true);
        action->show();
        run(owner, "nmcli", {"radio", "wifi", active ? "on" : "off"}, action,
            [=, this](bool ok, QString) {
                working(false);
                feedback(ok ? QString()
                            : tr2("Could not change Wi-Fi power.", "تعذّر تغيير حالة الواي فاي."));
                if (!ok)
                    return;
                if (!active) {
                    populate({});
                    status->setText(tr2("Wi-Fi is off.", "الواي فاي متوقف."));
                } else
                    QTimer::singleShot(1000, this, [this] { request(true); });
            });
    }
    void joinHidden() {
        working(true);
        action->show();
        joinHiddenNetwork(owner, action, [this](bool ok) {
            working(false);
            if (ok) {
                feedback({});
                request(false);
            } else
                action->setVisible(!action->text().isEmpty());
        });
    }
    void connectSelected() {
        const auto entry = networks->currentItem();
        if (busy || !entry || !entry->flags().testFlag(Qt::ItemIsEnabled))
            return;
        // Keep copies across nested dialogs. Never retain a row that a rescan can delete.
        const auto address = entry->data(Qt::UserRole).toString();
        const auto security = entry->data(Qt::UserRole + 1).toString();
        const auto name = entry->data(Qt::UserRole + 2).toString();
        working(true);
        QMessageBox confirm(QMessageBox::Question, tr2("Join network", "اتصال بالشبكة"),
                            tr2("Connect to this network?", "الاتصال بهذه الشبكة؟") + "\n" + name +
                                "\n" + address,
                            QMessageBox::Yes | QMessageBox::Cancel, owner);
        confirm.setTextFormat(Qt::PlainText);
        confirm.setDefaultButton(QMessageBox::Cancel);
        if (confirm.exec() != QMessageBox::Yes) {
            working(false);
            return;
        }
        action->show();
        joinAccessPoint(owner, address, security, name, action, [this](bool ok) {
            working(false);
            if (ok)
                request(true);
            else
                action->setVisible(!action->text().isEmpty());
        });
    }

  public:
    Wireless(Frame *w, QBoxLayout *page) : QObject(w), owner(w) {
        auto box = panel(page);
        auto row = new QHBoxLayout;
        box->addLayout(row);
        on = push(row, tr2("Turn Wi-Fi on", "تشغيل Wi-Fi"), [this] { power(true); });
        off = push(row, tr2("Turn Wi-Fi off", "إيقاف Wi-Fi"), [this] { power(false); });
        adapters->setObjectName("wifiDriver");
        adapters->setLayoutDirection(Qt::LeftToRight);
        adapters->hide();
        box->addWidget(adapters);
        networks->setObjectName("wirelessNetworks");
        networks->setMinimumHeight(146);
        networks->setAccessibleName(tr2("Wireless networks", "الشبكات اللاسلكية"));
        box->addWidget(networks);
        status->setObjectName("wifiStatus");
        box->addWidget(status);
        action->hide();
        box->addWidget(action);
        auto buttons = new QHBoxLayout;
        box->addLayout(buttons);
        scan = push(buttons, tr2("Scan for networks", "بحث عن شبكات"), [this] { request(true); });
        hidden = push(buttons, tr2("Hidden network…", "شبكة مخفية…"), [this] { joinHidden(); });
        hidden->setObjectName("wifiHidden");
        join = push(buttons, tr2("Join network…", "اتصال بالشبكة…"), [this] { connectSelected(); });
        join->setObjectName("joinWifi");
        controls();
        connect(networks, &QListWidget::currentItemChanged, this, [this] { controls(); });
        connect(networks, &QListWidget::itemDoubleClicked, this, [this] { connectSelected(); });
        auto poll = new QTimer(this);
        poll->setObjectName("wifiPoll");
        connect(poll, &QTimer::timeout, this, [this] {
            if (networks->isVisible() && !QApplication::activeModalWidget())
                request(false);
        });
        poll->start(5000);
    }
    void refresh() { request(true); }
};
} // namespace
std::function<void()> wirelessPanel(Frame *owner, QBoxLayout *page) {
    auto wireless = new Wireless(owner, page);
    return [wireless] { wireless->refresh(); };
}
QString driverReport() {
    QStringList report;
    report << tr2("Kernel", "النواة") + "  " + QSysInfo::kernelVersion();
    auto radios = wirelessDevices();
    report << "Wi-Fi  ·  " + (radios.isEmpty() ? tr2("No interface detected", "لم تُكتشف واجهة")
                                               : radios.join(", "));
    for (auto type : {"drm", "sound", "bluetooth"}) {
        QDir devices(QString("/sys/class/") + type);
        for (auto name : devices.entryList({"card[0-9]*", "hci[0-9]*"}, QDir::Dirs)) {
            if (name.contains('-'))
                continue;
            auto path = devices.filePath(name) + "/device";
            auto module = driver(path);
            if (!module.isEmpty())
                report << name + "  ·  " + module;
        }
    }
    QDir devices("/sys/bus/pci/devices");
    for (auto slot : devices.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        auto path = devices.filePath(slot);
        auto type = sysValue(path + "/class").mid(2, 2);
        const auto category = type == "02"   ? tr2("Network", "شبكة")
                              : type == "03" ? tr2("Graphics", "رسوميات")
                              : type == "04" ? tr2("Multimedia", "وسائط")
                                             : QString();
        if (category.isEmpty())
            continue;
        auto id = sysValue(path + "/vendor").mid(2) + ":" + sysValue(path + "/device").mid(2);
        auto module = driver(path);
        report << category + "  ·  " + id + "  ·  " +
                      (module.isEmpty() ? tr2("No driver bound", "لا يوجد تعريف مرتبط") : module);
    }
    auto sleep = sysValue("/sys/power/mem_sleep");
    if (!sleep.isEmpty())
        report << tr2("Sleep modes", "أوضاع السكون") + "  ·  " + sleep;
    return report.join('\n');
}
} // namespace DK
