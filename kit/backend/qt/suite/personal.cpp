#include "suite.hpp"
namespace Suite {
namespace {
QString keyFor(QDate date) {
    return date.toString(Qt::ISODate);
}
QString alarm(QString note, QDateTime when, int repeat) {
    auto key = "alerts/" + QUuid::createUuid().toString(QUuid::Id128);
    auto c = db();
    c.setValue(key, QStringList{when.toString(Qt::ISODate), QString::number(repeat), note});
    return key;
}
QMap<QString, QString> commandMap() {
    return {{"الكاميرا", "camera"},       {"camera", "camera"},       {"التقويم", "calendar"},
            {"calendar", "calendar"},     {"الساعة", "clock"},        {"clock", "clock"},
            {"الطقس", "weather"},         {"weather", "weather"},     {"الحاسبة", "calculator"},
            {"calculator", "calculator"}, {"خرائط", "maps"},          {"maps", "maps"},
            {"الطرفية", "terminal"},      {"terminal", "terminal"},   {"الإعدادات", "settings"},
            {"settings", "settings"},     {"الصور", "photos"},        {"photos", "photos"},
            {"تذكيرات", "reminders"},     {"reminders", "reminders"}, {"الملاحظات", "notes"},
            {"notes", "notes"},           {"اختصارات", "shortcuts"},  {"shortcuts", "shortcuts"},
            {"music", "music"},           {"الموسيقى", "music"}};
}
void openTool(Window *w, QString k) {
    if (k == "settings" || k == "notes" || k == "camera")
        w->start("dana-" + k);
    else
        w->launch(k);
}
} // namespace
void checkAlarms() {
    auto c = db();
    c.beginGroup("alerts");
    auto now = QDateTime::currentDateTime();
    for (auto key : c.childKeys()) {
        auto a = c.value(key).toStringList();
        if (a.size() != 3)
            continue;
        auto when = QDateTime::fromString(a[0], Qt::ISODate);
        if (!when.isValid() || when > now)
            continue;
        auto msg = QDBusMessage::createMethodCall("org.freedesktop.Notifications",
                                                  "/org/freedesktop/Notifications",
                                                  "org.freedesktop.Notifications", "Notify");
        msg << QString("Dana") << uint(0) << QString("org.danaos.reminders") << QString("Dana · دانة")
            << a[2].toHtmlEscaped() << QStringList{} << QVariantMap{} << int(0);
        auto result = QDBusConnection::sessionBus().call(msg, QDBus::Block, 3000);
        if (result.type() != QDBusMessage::ReplyMessage)
            continue;
        if (a[1].toInt() > 0) {
            do
                when = when.addDays(a[1].toInt());
            while (when <= now);
            a[0] = when.toString(Qt::ISODate);
            c.setValue(key, a);
        } else
            c.remove(key);
    }
}
bool Window::personal() {
    if (id == "calendar" || id == "reminders" || id == "clock") {
        auto bar = row();
        auto cal = new QCalendarWidget;
        RegionFormats fmt;
        cal->setCalendar(fmt.calendar);
        cal->setLocale(fmt.locale);
        fmt.configureCalendar(*cal, QDate::currentDate());
        cal->setGridVisible(false);
        cal->setSelectedDate(fmt.displayed(QDate::currentDate()));
        auto activeDay = [=] { return cal->selectedDate().addDays(-fmt.adjustment); };
        auto filter = row();
        auto range = choice(filter, {T("Day", "يوم"), T("Week", "أسبوع"), T("Month", "شهر")});
        range->setVisible(id == "calendar");
        range->setObjectName("range");
        auto bucket = new QComboBox;
        bucket->setEditable(true);
        bucket->addItem(T("All lists", "كل القوائم"));
        bucket->addItems(records("alertLists"));
        bucket->setObjectName("alertLists");
        bucket->setMinimumWidth(130);
        filter->addWidget(bucket);
        auto search = field(filter, T("Filter events", "بحث في المواعيد"));
        auto group = [=] {
            return bucket->currentText() == bucket->itemText(0) ? QString()
                                                                : bucket->currentText().trimmed();
        };
        if (id == "calendar") {
            auto summary = label("");
            auto update = [=] {
                auto d = activeDay();
                auto cfg = prefs();
                QCalendar ar(QCalendar::System::IslamicCivil);
                summary->setText(
                    fmt.locale.toString(d.addDays(cfg.value("gregorianAdjustment", 0).toInt()),
                                        "dddd d MMMM yyyy") +
                    "   ·   " +
                    QLocale("ar_SA").toString(d.addDays(cfg.value("hijriAdjustment", 0).toInt()),
                                              u"d MMMM yyyy", ar) +
                    " هـ");
            };
            bar->addWidget(summary, 1);
            update();
            connect(cal, &QCalendarWidget::selectionChanged, this, update);
            action(bar, T("Today", "اليوم"),
                   [=] { cal->setSelectedDate(fmt.displayed(QDate::currentDate())); });
            action(bar, T("Journal", "اليوميات"),
                   [=, this] { launch("journal", keyFor(activeDay())); });
            action(bar, T("Maps", "الخرائط"), [this] { launch("maps"); });
            area->addWidget(cal, 2);
        } else {
            cal->setParent(this);
            cal->hide();
        }
        if (id == "clock") {
            auto zone = timeZoneSelector(db().value("zone", "Asia/Riyadh").toString());
            bar->addWidget(zone);
            auto stamp = label("");
            stamp->setStyleSheet("font-size:26px;font-weight:bold;");
            bar->addWidget(stamp);
            auto update = [=] {
                auto z = zone->currentData().toString().toUtf8();
                stamp->setText(
                    QDateTime::currentDateTime(QTimeZone(z)).toString("yyyy-MM-dd  HH:mm:ss"));
            };
            update();
            tick(500, update);
            connect(zone, &QComboBox::currentIndexChanged, this, [=] {
                db().setValue("zone", zone->currentData());
                update();
            });
            auto worlds = label("");
            area->addWidget(worlds);
            auto worldTime = [=] {
                QStringList lines;
                for (auto z : records("zones").mid(0, 5))
                    lines << z.section('/', -1) + "  " +
                                 QDateTime::currentDateTime(QTimeZone(z.toUtf8())).toString("HH:mm");
                worlds->setText(lines.join("      "));
            };
            action(bar, T("Pin", "تثبيت"), [=] {
                remember("zones", zone->currentData().toString());
                worldTime();
            });
            action(bar, T("Unpin", "إزالة"), [=] {
                auto saved = records("zones");
                saved.removeAll(zone->currentData().toString());
                db().setValue("zones", saved);
                worldTime();
            });
            tick(10000, worldTime);
            worldTime();
            auto timer = row();
            auto watch = label("00:00.000");
            watch->setStyleSheet("font-size:28px;");
            timer->addWidget(watch, 1);
            auto elapsed = std::make_shared<QElapsedTimer>();
            auto saved = std::make_shared<qint64>(0);
            tick(50, [=] {
                watch->setText(QTime(0, 0)
                                   .addMSecs(*saved + (elapsed->isValid() ? elapsed->elapsed() : 0))
                                   .toString("hh:mm:ss.zzz"));
            });
            action(timer, T("Start / Pause", "بدء أو إيقاف"), [=] {
                if (elapsed->isValid()) {
                    *saved += elapsed->elapsed();
                    elapsed->invalidate();
                } else
                    elapsed->start();
            });
            action(timer, T("Reset", "تصفير"), [=] {
                elapsed->invalidate();
                *saved = 0;
            });
        }
        auto events = list();
        auto add = row();
        auto title = field(add, T("Event or reminder", "موعد أو تذكير"));
        if (id == "reminders")
            dictate(add, title);
        auto when = new QDateTimeEdit(QDateTime::currentDateTime().addSecs(300));
        when->setCalendarPopup(true);
        when->setLayoutDirection(Qt::LeftToRight);
        when->setDisplayFormat("yyyy/MM/dd HH:mm");
        add->addWidget(when);
        auto rep = choice(add, {T("Once", "مرة"), T("Daily", "يوميًا"), T("Weekly", "أسبوعيًا")});
        auto priority = choice(add, {T("Normal", "عادي"), T("High", "مهم")});
        auto refresh = [=, this] {
            events->clear();
            auto c = db();
            c.beginGroup("alerts");
            for (auto key : c.childKeys()) {
                auto data = c.value(key).toStringList();
                if (data.size() != 3)
                    continue;
                auto time = QDateTime::fromString(data[0], Qt::ISODate);
                auto listName = db().value("lists/" + key).toString();
                if (!group().isEmpty() && listName != group())
                    continue;
                if (!data[2].contains(search->text(), Qt::CaseInsensitive))
                    continue;
                if (id == "calendar") {
                    auto day = activeDay();
                    auto from = range->currentIndex() == 1   ? day.addDays(1 - day.dayOfWeek())
                                : range->currentIndex() == 2 ? QDate(day.year(), day.month(), 1)
                                                             : day;
                    auto until = range->currentIndex() == 2
                                     ? from.addMonths(1)
                                     : from.addDays(range->currentIndex() == 1 ? 7 : 1);
                    if (time.date() < from || time.date() >= until)
                        continue;
                }
                if (!listName.isEmpty())
                    data[2] = "[" + listName + "]  " + data[2];
                auto item = new QListWidgetItem(
                    fmt.dateTime(time) + "   " + data[2] + (data[1] == "0" ? "" : "  ↻"), events);
                item->setData(Qt::UserRole, key);
            }
        };
        connect(range, &QComboBox::currentIndexChanged, this, refresh);
        connect(bucket, &QComboBox::currentTextChanged, this, refresh);
        connect(search, &QLineEdit::textChanged, this, refresh);
        auto sync = [=] {
            when->setDate(activeDay());
            refresh();
        };
        connect(cal, &QCalendarWidget::selectionChanged, this, sync);
        refresh();
        action(add, T("Add", "إضافة"), [=, this] {
            if (title->text().trimmed().isEmpty() || when->dateTime() <= QDateTime::currentDateTime()) {
                showStatus(T("Enter a title and a future time.", "اختر عنوانًا ووقتًا لاحقًا."));
                return;
            }
            auto key = alarm((priority->currentIndex() ? "★ " : "") + title->text(), when->dateTime(),
                             QList<int>{0, 1, 7}[rep->currentIndex()]);
            auto listName = group();
            if (!listName.isEmpty()) {
                db().setValue("lists/" + key.section('/', 1), listName);
                remember("alertLists", listName);
                if (bucket->findText(listName) < 0)
                    bucket->addItem(listName);
            }
            title->clear();
            refresh();
        });
        auto bottom = row();
        action(bottom, T("Edit", "تعديل"), [=, this] {
            if (!events->currentItem())
                return;
            auto key = events->currentItem()->data(Qt::UserRole).toString();
            auto info = db().value("alerts/" + key).toStringList();
            if (info.size() != 3)
                return;
            QDialog d(this);
            d.setWindowTitle(T("Edit event", "تعديل الموعد"));
            QFormLayout layout(&d);
            QLineEdit note(info[2]), category(db().value("lists/" + key).toString());
            QDateTimeEdit time(QDateTime::fromString(info[0], Qt::ISODate));
            time.setCalendarPopup(true);
            QComboBox repeat;
            for (int n = 0; n < rep->count(); n++)
                repeat.addItem(rep->itemText(n));
            repeat.setCurrentIndex(QList<int>{0, 1, 7}.indexOf(info[1].toInt()));
            layout.addRow(T("Title", "العنوان"), &note);
            layout.addRow(T("Time", "الوقت"), &time);
            layout.addRow(T("List", "القائمة"), &category);
            layout.addRow(T("Repeat", "التكرار"), &repeat);
            QDialogButtonBox buttons(QDialogButtonBox::Save | QDialogButtonBox::Cancel);
            layout.addRow(&buttons);
            connect(&buttons, &QDialogButtonBox::accepted, &d, &QDialog::accept);
            connect(&buttons, &QDialogButtonBox::rejected, &d, &QDialog::reject);
            if (!d.exec() || note.text().trimmed().isEmpty() ||
                time.dateTime() <= QDateTime::currentDateTime())
                return;
            if (db().value("alerts/" + key).toStringList() != info)
                return;
            db().setValue("alerts/" + key,
                          QStringList{time.dateTime().toString(Qt::ISODate),
                                      QString::number(QList<int>{0, 1, 7}.value(repeat.currentIndex())),
                                      note.text()});
            db().setValue("lists/" + key, category.text().trimmed());
            if (!category.text().trimmed().isEmpty())
                remember("alertLists", category.text().trimmed());
            refresh();
        });
        action(bottom, T("Complete selected", "إنهاء المحدد"), [=] {
            if (auto i = events->currentItem()) {
                db().remove("lists/" + i->data(Qt::UserRole).toString());
                db().remove("alerts/" + i->data(Qt::UserRole).toString());
                refresh();
            }
        });
        if (id == "clock") {
            auto seconds = new QSpinBox;
            seconds->setRange(1, 86400);
            seconds->setValue(60);
            seconds->setSuffix(T(" s", " ثانية"));
            bottom->addWidget(seconds);
            action(bottom, T("Start timer", "بدء المؤقّت"), [=] {
                alarm(T("Timer", "المؤقّت"), QDateTime::currentDateTime().addSecs(seconds->value()), 0);
                refresh();
            });
        }
        bottom->addStretch();
        action(bottom, T("Refresh", "تحديث"), refresh);
        showStatus(T("Alerts are delivered while signed in.", "تصلك التنبيهات أثناء تسجيل الدخول."));
        return true;
    }
    if (id == "assistant") {
        auto search = field(row(), T("Search conversations", "بحث في سجل المحادثات"));
        auto lines = list(records(id));
        connect(search, &QLineEdit::textChanged, this, [=](QString s) {
            for (int i = 0; i < lines->count(); i++)
                lines->item(i)->setHidden(!lines->item(i)->text().contains(s, Qt::CaseInsensitive));
        });
        auto bar = row();
        auto input = field(
            bar, T("Open clock · remind 10 shopping · time", "افتح الساعة · ذكرني 10 تسوق · الوقت"));
        dictate(bar, input);
        auto speak = new QCheckBox(T("Read aloud", "نطق الرد"));
        bar->addWidget(speak);
        auto go = [=, this] {
            auto q = input->text().trimmed();
            if (q.isEmpty())
                return;
            auto cmd = q.toLower();
            cmd.remove(QRegularExpression("^(افتح|open) +"));
            auto tools = commandMap();
            QString reply = T("Try an app name, time, or remind followed by minutes and a title.",
                              "جرّب اسم تطبيق، أو الوقت، أو ذكرني ثم الدقائق والعنوان.");
            if (cmd.startsWith("run ") || cmd.startsWith("شغل ")) {
                auto label = q.section(' ', 1).trimmed();
                if (records("workflows").contains(label)) {
                    launch("shortcuts", label);
                    reply = T("Review the shortcut and press Run.", "راجع خطوات الاختصار واضغط تشغيل.");
                }
            } else if (cmd.startsWith("weather ") || cmd.startsWith("طقس ")) {
                launch("weather", q.section(' ', 1));
                reply = T("Opening weather", "فتح الطقس");
            } else if (cmd.startsWith("map ") || cmd.startsWith("خريطة ")) {
                launch("maps", q.section(' ', 1));
                reply = T("Opening maps", "فتح الخرائط");
            } else if (cmd.startsWith("define ") || cmd.startsWith("معنى ")) {
                launch("dictionary", q.section(' ', 1));
                reply = T("Opening dictionary", "فتح القاموس");
            } else if (tools.contains(cmd)) {
                openTool(this, tools[cmd]);
                reply = T("Opening ", "فتح ") + cmd;
            } else if (cmd == "الوقت" || cmd == "time")
                reply = RegionFormats().dateTime(QDateTime::currentDateTime());
            else if (auto m = QRegularExpression("^(?:ذكرني|remind) ([0-9]{1,5}) (.+)$").match(cmd);
                     m.hasMatch() && m.captured(1).toInt() > 0) {
                alarm(m.captured(2), QDateTime::currentDateTime().addSecs(60 * m.captured(1).toInt()),
                      0);
                reply = T("Reminder scheduled", "حُفظ التذكير");
            }
            history(lines, id, q + "\n" + reply);
            if (speak->isChecked())
                run("espeak-ng", {"--stdin", "-v", rtl() ? "ar" : "en"}, {}, reply.toUtf8());
            input->clear();
        };
        action(bar, T("Send", "إرسال"), go);
        connect(input, &QLineEdit::returnPressed, this, go);
        action(bar, T("Clear", "مسح"), [=, this] {
            db().remove(id);
            lines->clear();
        });
        showStatus(
            T("Local commands · dictate, review, then send", "أوامر محلية · أمْلِ النص وراجعه ثم أرسله"));
        return true;
    }
    if (id == "calculator" || id == "dictionary" || id == "weather" || id == "maps") {
        auto top = row();
        bool calc = id == "calculator", dict = id == "dictionary", weather = id == "weather";
        auto query = field(top,
                           calc   ? "sqrt(81) / 3   ·   5 km to m"
                           : dict ? T("Look up a word", "ابحث عن كلمة")
                                  : T("City or place", "مدينة أو مكان"),
                           fileArg);
        auto unit = label("");
        unit->setStyleSheet("font-size:21px;font-weight:600;");
        area->addWidget(unit);
        auto result = output();
        if (calc) {
            result->setLayoutDirection(Qt::LeftToRight);
            query->setLayoutDirection(Qt::LeftToRight);
        }
        auto saved = list(records(id));
        saved->setMaximumHeight(125);
        connect(saved, &QListWidget::itemActivated, this,
                [=](auto i) { query->setText(i->text().section(" = ", 0, 0)); });
        auto runSearch = [=, this] {
            auto q = query->text().trimmed();
            if (q.isEmpty())
                return;
            if (calc) {
                if (!QRegularExpression("^[0-9a-zA-Z ().,*/^+%!-]{1,180}$").match(q).hasMatch())
                    return;
                run(
                    "qalc", {"-t", "--", q},
                    [=, this](QString ans) {
                        result->setPlainText(ans);
                        history(saved, id, q + " = " + ans.left(100));
                    },
                    {}, 6000);
            } else if (!weather && !dict) {
                history(saved, id, q);
                task({"places", q, rtl() ? "ar" : "en"},
                     [=](QString text) { result->setPlainText(text); });

            } else
                task({id, q, rtl() ? "ar" : "en"}, [=, this](QString s) {
                    if (weather) {
                        auto c = s.section('\n', 0, 0).toDouble();
                        auto name = q + "  " + RegionFormats().degrees(c);
                        unit->setText(name);
                        prefs().setValue("weatherReading", name);
                        prefs().setValue("weatherAt", QDateTime::currentSecsSinceEpoch());
                        s = s.section('\n', 1);
                    }
                    result->setPlainText(s);
                    history(saved, id, q);
                });
        };
        action(top, calc ? QString("=") : T("Search", "بحث"), runSearch);
        connect(query, &QLineEdit::returnPressed, this, runSearch);
        if (calc) {
            auto grid = new QGridLayout;
            area->insertLayout(2, grid, 2);
            int i = 0;
            for (auto s :
                 QStringList{"7", "8", "9", "/", "sqrt(", "(", "4", "5", "6", "*", "sin(", ")",
                             "1", "2", "3", "-", "cos(",  "^", "0", ".", "π", "+", "⌫",    "C"}) {
                auto b = new QPushButton(s);
                grid->addWidget(b, i / 6, i % 6);
                i++;
                connect(b, &QPushButton::clicked, this, [=] {
                    if (s == "C")
                        query->clear();
                    else if (s == "⌫")
                        query->backspace();
                    else
                        query->insert(s == "π" ? "pi" : s);
                });
            }
            auto units = choice(top, {T("Convert", "تحويل"), "km → m", "ft → cm", "kg → lb", "mi → km",
                                      "h → min", "L → mL", "degC → degF"});
            connect(units, &QComboBox::activated, this, [=](int index) {
                if (index == 0)
                    return;
                auto value = query->text().trimmed();
                if (value.isEmpty())
                    value = "1";
                query->setText(value + " " + units->itemText(index).replace(" → ", " to "));
                units->setCurrentIndex(0);
                runSearch();
            });
            action(top, T("Graph", "رسم"), [=, this] { launch("grapher", query->text()); });
        } else if (dict) {
            action(top, T("Translate", "ترجمة"), [=, this] { translateText(this, query->text()); });
            if (!fileArg.isEmpty())
                runSearch();
        } else if (!weather) {
            result->setMaximumHeight(100);
            auto bottom = row();
            action(bottom, T("Map", "الخريطة"), [=] {
                if (!query->text().isEmpty())
                    openPage("https://www.openstreetmap.org/search?query=" + urlPart(query->text()));
            });
            auto dest = field(bottom, T("Destination", "الوجهة"));
            action(bottom, T("Directions", "الاتجاهات"), [=, this] {
                task({"route", query->text(), dest->text()}, [](QString link) {
                    if (link.startsWith("https://www.openstreetmap.org/"))
                        openPage(link);
                });
            });
            action(bottom, T("Copy route", "نسخ المسار"), [=, this] {
                task({"route", query->text(), dest->text()},
                     [](QString s) { qApp->clipboard()->setText(s); });
            });
            showStatus(
                T("Searches and routes open in OpenStreetMap. Double-click a saved place to reuse it.",
                  "تُفتح النتائج في OpenStreetMap. انقر مرتين على مكان محفوظ لاستخدامه."));
        } else
            showStatus("Open-Meteo · " +
                       T("Search to update the menu bar", "ابحث لتحديث شريط القوائم"));
        return true;
    }
    return false;
}
} // namespace Suite
