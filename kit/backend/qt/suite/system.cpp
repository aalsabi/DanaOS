#include "suite.hpp"
#include <qtermwidget6/qtermwidget.h>
#include <csignal>
namespace Suite {
class Chart : public QWidget {
  public:
    QList<qreal> data;
    Chart() { setMinimumHeight(85); }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.fillRect(rect(), QColor(35, 128, 178, 20));
        QPainterPath path;
        int n = 0;
        for (auto v : data) {
            auto pt = QPointF(n++ * width() / 89., height() * (1. - v));
            if (n == 1)
                path.moveTo(pt);
            else
                path.lineTo(pt);
        }
        p.setPen(QPen(QColor("#169eb2"), 3));
        p.drawPath(path);
    }
};
bool Window::systemTools() {
    if (id == "terminal") {
        auto bar = row();
        auto tabs = new QTabWidget;
        tabs->setTabsClosable(true);
        tabs->setMovable(true);
        area->addWidget(tabs, 1);
        auto size = new QSpinBox;
        size->setRange(8, 40);
        size->setValue(db().value("terminalSize", 13).toInt());
        auto scheme = new QComboBox;
        scheme->addItems({"Linux", "SolarizedLight", "DarkPastels", "BlackOnWhite"});
        scheme->setCurrentText(db().value("terminalTheme", "Linux").toString());
        auto style = [=](QTermWidget *t) {
            QFont f = QFontDatabase::systemFont(QFontDatabase::FixedFont);
            f.setPointSize(size->value());
            t->setTerminalFont(f);
            t->setColorScheme(scheme->currentText());
        };
        auto profiles = row();
        auto working = field(profiles, T("Start in folder", "مجلد البدء"),
                             db().value("termFolder", QDir::homePath()).toString());
        action(profiles, T("Browse", "تصفّح"), [=, this] {
            auto d = QFileDialog::getExistingDirectory(this, {}, working->text());
            if (!d.isEmpty()) {
                working->setText(d);
                db().setValue("termFolder", d);
            }
        });
        auto saved = choice(profiles, records("termProfiles"));
        action(profiles, T("Save profile", "حفظ ملف التعريف"), [=, this] {
            auto name = QInputDialog::getText(this, windowTitle(), T("Name", "الاسم")).trimmed();
            if (name.isEmpty() || name.contains('/') || !QDir(working->text()).exists())
                return;
            remember("termProfiles", name);
            db().setValue(
                "terms/" + name,
                QStringList{scheme->currentText(), QString::number(size->value()), working->text()});
            if (saved->findText(name) < 0)
                saved->addItem(name);
            saved->setCurrentText(name);
        });
        connect(saved, &QComboBox::textActivated, this, [=](QString s) {
            auto values = records("terms/" + s);
            if (values.size() != 3)
                return;
            scheme->setCurrentText(values[0]);
            size->setValue(values[1].toInt());
            working->setText(values[2]);
        });
        auto spawn = [=, this](bool split) {
            QSplitter *group = split ? qobject_cast<QSplitter *>(tabs->currentWidget()) : nullptr;
            if (!group) {
                group = new QSplitter(Qt::Horizontal);
                tabs->setCurrentIndex(tabs->addTab(group, T("Terminal", "الطرفية")));
            }
            auto t = new QTermWidget(0, group);
            t->setLayoutDirection(Qt::LeftToRight);
            t->setWorkingDirectory(QFileInfo(working->text()).isDir() ? working->text()
                                                                      : QDir::homePath());
            style(t);
            group->addWidget(t);
            t->startShellProgram();
            t->setFocus();
            connect(t, &QTermWidget::finished, this, [=] {
                if (group->count() == 1) {
                    tabs->removeTab(tabs->indexOf(group));
                    group->deleteLater();
                } else
                    t->deleteLater();
            });
        };
        auto change = [=] {
            db().setValue("terminalSize", size->value());
            db().setValue("terminalTheme", scheme->currentText());
            for (auto t : tabs->findChildren<QTermWidget *>())
                style(t);
        };
        connect(size, &QSpinBox::valueChanged, this, change);
        connect(scheme, &QComboBox::currentIndexChanged, this, change);
        action(bar, T("New tab", "تبويب جديد"), [=] { spawn(false); });
        action(bar, T("Split", "تقسيم"), [=] { spawn(true); });
        action(bar, T("Find", "بحث"), [=] {
            if (auto tab = tabs->currentWidget())
                if (auto term = tab->findChild<QTermWidget *>())
                    term->toggleShowSearchBar();
        });
        connect(tabs, &QTabWidget::tabCloseRequested, this, [=, this](int i) {
            if (QMessageBox::question(this, windowTitle(),
                                      T("Close this session?", "إغلاق هذه الجلسة؟")) ==
                QMessageBox::Yes) {
                auto tab = tabs->widget(i);
                tabs->removeTab(i);
                tab->deleteLater();
            }
        });
        bar->addStretch();
        bar->addWidget(size);
        bar->addWidget(scheme);
        spawn(false);
        return true;
    }
    if (id == "activity") {
        auto meter = label("");
        area->addWidget(meter);
        auto io = label("");
        area->addWidget(io);
        auto prior = std::make_shared<QList<qint64>>();
        auto clock = std::make_shared<QElapsedTimer>();
        clock->start();
        auto chart = new Chart;
        area->addWidget(chart);
        auto bar = row();
        auto filter = field(bar, T("Process name or PID", "اسم العملية أو رقمها"));
        auto view = list();
        auto last = std::make_shared<QPair<double, double>>();
        auto refresh = [=] {
            auto parts = readFile("/proc/stat").section('\n', 0, 0).simplified().split(' ');
            double total = 0;
            for (int i = 1; i <= 8; i++)
                total += parts.value(i).toDouble();
            double idle = parts.value(4).toDouble() + parts.value(5).toDouble();
            auto usage = 1 - (idle - last->second) / qMax(1., total - last->first);
            *last = {total, idle};
            chart->data.append(usage);
            if (chart->data.size() > 90)
                chart->data.removeFirst();
            chart->update();
            auto mem = readFile("/proc/meminfo").simplified().split(' ');
            int avail = mem.value(mem.indexOf("MemAvailable:") + 1).toInt();
            qint64 down = 0, up = 0;
            for (auto line : readFile("/proc/net/dev").split('\n'))
                if (line.contains(':')) {
                    auto values = line.section(':', 1).simplified().split(" ");
                    down += values.value(0).toLongLong();
                    up += values.value(8).toLongLong();
                }
            qint64 reads = 0, writes = 0;
            for (auto line : readFile("/proc/diskstats").split('\n')) {
                auto s = line.simplified().split(' ');
                auto dev = s.value(2);
                if (dev.isEmpty() || dev.startsWith("loop") || dev.startsWith("dm-") ||
                    QFile::exists("/sys/class/block/" + dev + "/partition"))
                    continue;
                reads += s.value(5).toLongLong() * 512;
                writes += s.value(9).toLongLong() * 512;
            }
            QList<qint64> counters{reads, writes, down, up};
            auto ms = qMax<qint64>(1, clock->restart());
            auto rate = [&](int i) {
                return QString::number(
                    qMax<qint64>(0, counters[i] - prior->value(i, counters[i])) / (ms * 1000.), 'f', 2);
            };
            auto line = T("Disk read / write ", "القرص قراءة وكتابة ") + rate(0) + " / " + rate(1) +
                        " MB/s   " + T("Network ", "الشبكة ") + rate(2) + " / " + rate(3) + " MB/s";
            for (auto bat : QDir("/sys/class/power_supply").entryList({"BAT*"}, QDir::Dirs)) {
                auto power = readFile("/sys/class/power_supply/" + bat + "/power_now").trimmed();
                if (!power.isEmpty())
                    line += "   " + bat + " " + QString::number(power.toDouble() / 1e6, 'f', 1) + " W";
            }
            io->setText(line);
            *prior = counters;
            meter->setText(QString("CPU %1%    RAM %2 / %3 MiB    ↓ %4 MB    ↑ %5 MB    %6 %7 GB")
                               .arg(qRound(usage * 100))
                               .arg((mem.value(1).toInt() - avail) / 1024)
                               .arg(mem.value(1).toInt() / 1024)
                               .arg(down / 1000000)
                               .arg(up / 1000000)
                               .arg(T("Free", "متاح"))
                               .arg(QStorageInfo::root().bytesAvailable() / 1000000000));
            auto current = view->currentItem() ? view->currentItem()->data(Qt::UserRole).toInt() : 0;
            auto pos = view->verticalScrollBar()->value();
            view->clear();
            for (auto pid : QDir("/proc").entryList(QDir::Dirs)) {
                if (!pid.toInt())
                    continue;
                auto cmd = readFile("/proc/" + pid + "/comm").trimmed();
                if (!cmd.contains(filter->text(), Qt::CaseInsensitive) && !pid.contains(filter->text()))
                    continue;
                auto rss =
                    readFile("/proc/" + pid + "/statm").simplified().section(' ', 1, 1).toLongLong() *
                    4 / 1024;
                auto item = new QListWidgetItem(
                    pid + "     " + cmd + "     " + QString::number(rss) + " MiB", view);
                item->setData(Qt::UserRole, pid.toInt());
                if (pid.toInt() == current)
                    view->setCurrentItem(item);
            }
            view->verticalScrollBar()->setValue(pos);
        };
        action(bar, T("End process", "إنهاء العملية"), [=, this] {
            if (!view->currentItem())
                return;
            auto pid = view->currentItem()->data(Qt::UserRole).toInt();
            QString root = "/proc/" + QString::number(pid);
            auto info = readFile(root + "/stat");
            auto token = info.mid(info.lastIndexOf(')') + 1).simplified().section(' ', 19, 19);
            if (pid < 2 || token.isEmpty() || QFileInfo(root).ownerId() != getuid())
                return;
            if (QMessageBox::warning(
                    this, windowTitle(),
                    T("Unsaved changes may be lost. End ", "قد تفقد تغييرات غير محفوظة. إنهاء ") +
                        view->currentItem()->text() + "?",
                    QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes)
                return;
            auto fresh = readFile(root + "/stat");
            if (fresh.mid(fresh.lastIndexOf(')') + 1).simplified().section(' ', 19, 19) == token)
                ::kill(pid, SIGTERM);
        });
        tick(2500, refresh);
        refresh();
        return true;
    }
    if (id == "console" || id == "hardware" || id == "midi" || id == "print" || id == "directory" ||
        id == "profiles") {
        auto bar = row();
        auto filter = field(bar, T("Filter", "تصفية"));
        auto log = output();
        log->setLayoutDirection(Qt::LeftToRight);
        auto source = std::make_shared<QString>();
        auto draw = [=] {
            log->setPlainText(
                source->split('\n').filter(filter->text(), Qt::CaseInsensitive).join("\n"));
        };
        connect(filter, &QLineEdit::textChanged, this, draw);
        auto display = [=, this](QString text) {
            if (id == "print" && !source->isEmpty() && text != *source) {
                auto notice = QDBusMessage::createMethodCall("org.freedesktop.Notifications",
                                                             "/org/freedesktop/Notifications",
                                                             "org.freedesktop.Notifications", "Notify");
                auto title = T("Print queue changed", "تغيّرت قائمة الطباعة");
                notice << QString("Dana") << uint(0) << QString("org.danaos.print") << windowTitle()
                       << title << QStringList{} << QVariantMap{} << int(5000);
                QDBusConnection::sessionBus().asyncCall(notice);
                showStatus(title);
            }
            *source = text;
            draw();
        };
        auto type = choice(bar, id == "console" ? QStringList{T("All", "الكل"), T("Errors", "الأخطاء"),
                                                              T("Warnings", "التحذيرات")}
                                                : QStringList{});
        type->setVisible(id == "console");
        auto period = choice(bar, {T("This boot", "الإقلاع الحالي"), T("Last hour", "آخر ساعة"),
                                   T("Today", "اليوم"), T("Previous boot", "الإقلاع السابق")});
        period->setVisible(id == "console");
        auto refresh = [=, this] {
            if (id == "console")
                run("journalctl",
                    {QStringList{"--boot=0", "--since=-1h", "--since=today",
                                 "--boot=-1"}[period->currentIndex()],
                     "-p", QStringList{"7", "3", "4"}[type->currentIndex()], "-n", "600", "--no-pager"},
                    display);
            else
                task({id}, display);
        };
        auto button = action(bar, T("Refresh", "تحديث"), refresh);
        connect(period, &QComboBox::currentIndexChanged, button, &QPushButton::click);
        connect(type, &QComboBox::currentIndexChanged, button, &QPushButton::click);
        action(bar, T("Export", "تصدير"), [=, this] {
            auto name = QFileDialog::getSaveFileName(this, {}, id + ".txt");
            if (!name.isEmpty() && !writeData(name, log->toPlainText().toUtf8()))
                showStatus(T("Cannot export", "تعذّر التصدير"));
        });
        if (id == "console" || id == "print")
            tick(8000, [=] {
                if (!log->textCursor().hasSelection())
                    refresh();
            });
        auto r = row();
        if (id == "print") {
            auto job = field(r, T("Job ID", "رقم الطلب"));
            for (auto op : QStringList{"hold", "resume", "cancel"})
                action(r,
                       op == "hold"     ? T("Hold", "تعليق")
                       : op == "resume" ? T("Resume", "استئناف")
                                        : T("Cancel", "إلغاء"),
                       [=, this] {
                           if (!QRegularExpression("^[0-9]{1,8}$").match(job->text()).hasMatch())
                               return;
                           if (op == "cancel") {
                               if (QMessageBox::question(this, windowTitle(),
                                                         T("Cancel job?", "إلغاء طلب الطباعة؟")) ==
                                   QMessageBox::Yes)
                                   run("cancel", {job->text()});
                           } else
                               run("lp", {"-i", job->text(), "-H", op});
                       });
            action(r, T("Printers", "الطابعات"), [this] { start("system-config-printer"); });
        }
        if (id == "midi") {
            auto a = field(r, T("Output port", "منفذ الخرج"));
            auto b = field(r, T("Input port", "منفذ الدخل"));
            auto pair = row();
            for (auto entry : QList<QPair<QString, QLineEdit *>>{{"-o", a}, {"-i", b}}) {
                auto ports = new QListWidget;
                pair->addWidget(ports);
                ports->setAccessibleName(entry.second->placeholderText());
                connect(ports, &QListWidget::currentTextChanged, entry.second, &QLineEdit::setText);
                auto read = [=, this] {
                    run("pw-link", {entry.first}, [=](QString s) {
                        ports->clear();
                        for (auto v : s.split('\n', Qt::SkipEmptyParts))
                            ports->addItem(v.trimmed());
                    });
                };
                connect(button, &QPushButton::clicked, this, read);
                read();
            }
            action(r, T("Disconnect", "فصل"), [=, this] {
                if (!a->text().isEmpty() && !b->text().isEmpty() && !a->text().startsWith('-') &&
                    !b->text().startsWith('-'))
                    run("pw-link", {"-d", a->text(), b->text()}, [=](QString) { refresh(); });
            });
            action(r, T("Connect", "توصيل"), [=, this] {
                if (a->text().startsWith('-') || b->text().startsWith('-') || a->text().isEmpty() ||
                    b->text().isEmpty())
                    return;
                run("pw-link", {a->text(), b->text()}, [=](QString) {
                    remember("links", a->text() + " → " + b->text());
                    refresh();
                });
            });
            action(r, "SoundCraft", [this] { start("soundcraft"); });
        }
        if (id == "directory") {
            auto domain = field(r, T("Work domain", "نطاق العمل"));
            action(r, T("Discover", "اكتشاف"), [=, this] {
                if (QRegularExpression("^[a-zA-Z0-9][a-zA-Z0-9.-]+$").match(domain->text()).hasMatch())
                    run("realm", {"discover", domain->text()}, display);
            });
            action(r, T("Check account", "فحص الحساب"), [=, this] {
                auto user = QInputDialog::getText(this, windowTitle(), "user@domain").trimmed();
                if (QRegularExpression("^[A-Za-z0-9_][a-zA-Z0-9_.@-]{0,230}$").match(user).hasMatch())
                    run("id", {"--", user}, display);
            });
            action(r, T("Join in terminal", "انضمام عبر الطرفية"), [=, this] {
                if (QRegularExpression("^[a-zA-Z0-9][a-zA-Z0-9.-]+$")
                        .match(domain->text())
                        .hasMatch() &&
                    QMessageBox::question(
                        this, windowTitle(),
                        T("Join this device to the work domain?", "ربط الجهاز بنطاق العمل؟"),
                        QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes)
                    start("foot", {"sudo", "realm", "join", domain->text()});
            });
        }
        if (id == "profiles") {
            action(r, T("Assign to device", "تعيين للجهاز"), [=, this] {
                auto pick = [&](QString kind, QString title) {
                    auto matches =
                        QRegularExpression("/org/freedesktop/ColorManager/" + kind + "/[A-Za-z0-9_]+")
                            .globalMatch(*source);
                    QStringList values;
                    while (matches.hasNext())
                        values << matches.next().captured();
                    values.removeDuplicates();
                    if (values.isEmpty()) {
                        showStatus(T("No entries found", "لا توجد عناصر متاحة"));
                        return QString();
                    }
                    return QInputDialog::getItem(this, windowTitle(), title, values, 0, false);
                };
                auto device = pick("devices", T("Device", "الجهاز"));
                if (device.isEmpty())
                    return;
                auto profile = pick("profiles", T("Profile", "ملف الألوان"));
                if (profile.isEmpty())
                    return;
                if (QMessageBox::question(this, windowTitle(),
                                          T("Set default profile?", "تعيين ملف الألوان الافتراضي؟") +
                                              "\n" + device + "\n" + profile) == QMessageBox::Yes)
                    task({"associate", device, profile}, [=](QString) { refresh(); });
            });
        }
        if (id == "profiles")
            action(r, T("Inspect and import ICC", "فحص واستيراد ICC"), [=, this] {
                auto f = QFileDialog::getOpenFileName(this, {}, {}, "ICC (*.icc *.icm)");
                if (f.isEmpty())
                    return;
                QFile icc(f);
                if (!icc.open(QIODevice::ReadOnly) || icc.size() > 16777216 ||
                    !QColorSpace::fromIccProfile(icc.readAll()).isValid()) {
                    showStatus(T("Invalid profile", "ملف ألوان غير صالح"));
                    return;
                }
                run("colormgr", {"import-profile", f}, display);
            });
        refresh();
        return true;
    }
    if (id == "reader") {
        auto r = row();
        action(r, T("Start Orca", "تشغيل القارئ"), [this] { start("orca"); });
        action(r, T("Preferences and shortcuts", "التفضيلات والاختصارات"),
               [this] { start("orca", {"--setup"}); });
        action(r, T("Stop", "إيقاف"), [this] { start("orca", {"--quit"}); });
        auto p = row();
        auto lang = choice(p, {"ar", "en"});
        auto speed = new QSlider(Qt::Horizontal);
        speed->setRange(80, 350);
        speed->setValue(db().value("voiceSpeed", 155).toInt());
        connect(speed, &QSlider::valueChanged, this, [](int n) { db().setValue("voiceSpeed", n); });
        auto boot = new QCheckBox(T("Start Orca when I sign in", "بدء قارئ الشاشة عند تسجيل الدخول"));
        auto dir = Paths::writableLocation(Paths::GenericConfigLocation) + "/autostart";
        auto file = dir + "/dana-orca.desktop";
        boot->setChecked(QFile::exists(file));
        area->addWidget(boot);
        connect(boot, &QCheckBox::clicked, this, [=, this](bool on) {
            bool ok =
                on ? (QDir().mkpath(dir) &&
                      writeData(
                          file,
                          "[Desktop Entry]\nType=Application\nName=Orca\nExec=orca\nTryExec=orca\n"))
                   : QFile::remove(file);
            if (!ok) {
                boot->setChecked(!on);
                showStatus(T("Cannot save", "تعذّر الحفظ"));
            }
        });
        p->addWidget(speed);
        auto line =
            field(row(), T("Speech sample", "تجربة الصوت"), T("Welcome to Dana", "مرحبًا بك في دانة"));
        action(p, T("Test voice", "تجربة النطق"), [=, this] {
            run("espeak-ng",
                {"--stdin", "-s", QString::number(speed->value()), "-v", lang->currentText()}, {},
                line->text().toUtf8());
        });
        area->addStretch();
        return true;
    }
    return false;
}
} // namespace Suite
