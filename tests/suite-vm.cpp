#include <QtTest>
#include "suite.hpp"
using namespace Suite;
using SuiteWindow = Suite::Window;
#define CHECK(condition)                                                                               \
    do {                                                                                               \
        if (!(condition)) {                                                                            \
            qCritical() << "FAILED" << __LINE__ << #condition;                                         \
            ++bad;                                                                                     \
        } else                                                                                         \
            ++passed;                                                                                  \
    } while (false)
int main(int argc, char **argv) {
    QApplication app(argc, argv);
    int passed = 0, bad = 0;
    if (!QFile::exists("/opt/qa/qa.service") || !readFile("/proc/cmdline").contains("dana.quality") ||
        getuid() == 0)
        return 3;
    auto data = readFile("/usr/share/danaos/entries.tsv").trimmed().split('\n');
    auto check = [&](Window &w) {
        return w.personal() || w.documents() || w.media() || w.systemTools() || w.extra();
    };
    for (bool ar : {true, false}) {
        prefs().setValue("arabic", ar);
        applyTheme();
        {
            std::unique_ptr<Frame> store(utility(Dana::Tool::Software, {}));
            auto open = store->findChild<QPushButton *>("storeDanaApps");
            CHECK(open);
            store->show();
            if (open) {
                qInfo() << "STORE-BEFORE" << open->isEnabled();
                CHECK(QTest::qWaitFor([=] { return open->isVisible() && open->isEnabled(); }, 15000));
                qInfo() << "STORE-AFTER" << open->isEnabled();
                open->click();
            }
            auto more = store->findChild<QPushButton *>("storeShowDetails");
            CHECK(more);
            auto view = more ? more->parentWidget()->findChild<QListWidget *>() : nullptr;
            CHECK(view && view->count() == 46);
            if (view && more) {
                int validated = 0;
                for (int j = 0; j < view->count(); j++) {
                    view->setCurrentRow(j);
                    more->click();
                    auto d = store->findChild<QDialog *>("storeDetails");
                    CHECK(d);
                    if (!d)
                        break;
                    bool shown = false;
                    for (auto l : d->findChildren<QLabel *>())
                        if (l->pixmap().width() > 250)
                            shown = true;
                    CHECK(shown);
                    if (shown)
                        validated++;
                    delete d;
                }
                qInfo() << "STORE-DETAILS" << ar << validated;
            }
        }
        for (auto line : data) {
            auto e = line.split('\t');
            auto key = e[1];
            qInfo() << "OPEN" << e[0] << key << ar;
            app.setDesktopFileName("org.danaos." + key);
            SuiteWindow w(key, e[ar ? 3 : 2], QString());
            CHECK(check(w));
            w.show();
            QTest::qWait(95);
            CHECK(w.isVisible() && w.area->count() > 0);
            CHECK(!w.grab().isNull());
            if (qEnvironmentVariableIsSet("DANA_STORE_PREVIEWS")) {
                auto folder = QDir::homePath() + "/store-captures/";
                QDir().mkpath(folder);
                if (key == "player") {
                    for (auto l : w.findChildren<QListWidget *>())
                        if (l->count()) {
                            l->setCurrentRow(0);
                            l->itemActivated(l->item(0));
                            break;
                        }
                    QTest::qWait(1300);
                }
                CHECK(w.grab()
                          .scaledToWidth(740, Qt::SmoothTransformation)
                          .save(folder + key + (ar ? "-ar.png" : "-en.png")));
            }
            CHECK(QFile::exists("/usr/share/applications/org.danaos." + key + ".desktop"));
            CHECK(!QIcon("/usr/share/icons/hicolor/scalable/apps/org.danaos." + key + ".svg")
                       .pixmap(64)
                       .isNull());
            if (ar)
                continue;
            auto button = [&](QString title) -> QPushButton * {
                for (auto b : w.findChildren<QPushButton *>())
                    if (b->text() == title)
                        return b;
                return nullptr;
            };
            auto click = [&](QString title) {
                auto b = button(title);
                CHECK(b);
                if (b)
                    b->click();
            };
            if (key == "contacts") {
                auto table = w.findChild<QTableWidget *>("contacts");
                CHECK(table);
                if (table) {
                    table->setRowCount(1);
                    {
                        QSignalBlocker quiet(table);
                        table->setItem(0, 0, new QTableWidgetItem("Dana"));
                        table->setItem(0, 1, new QTableWidgetItem("55501"));
                        table->setItem(0, 2, new QTableWidgetItem("a@example.invalid"));
                    }
                    table->item(0, 0)->setText("دانة");
                    table->setCurrentCell(0, 1);
                    auto c = QJsonDocument::fromJson(db().value("localCards").toByteArray()).array();
                    CHECK(c.size() == 1 && c.at(0).toArray().at(0).toString() == "دانة");
                    click("Copy number");
                    CHECK(qApp->clipboard()->text() == "55501");
                    SuiteWindow v(key, "Contacts", {});
                    CHECK(v.media());
                    auto second = v.findChild<QTableWidget *>("contacts");
                    CHECK(second && second->rowCount() == 1 && second->item(0, 1)->text() == "55501");
                }
            }
            if (key == "grapher") {
                auto box = w.findChild<QComboBox *>();
                CHECK(box);
                if (box) {
                    box->setCurrentIndex(1);
                    QTest::qWait(50);
                    for (auto v : w.findChildren<QSpinBox *>())
                        if (v->suffix() == "°") {
                            CHECK(v->isVisible());
                            v->setValue(60);
                        }
                }
            }
            if (key == "reader") {
                auto a = w.findChild<QCheckBox *>();
                CHECK(a);
                if (a) {
                    auto path = Paths::writableLocation(Paths::GenericConfigLocation) +
                                "/autostart/dana-orca.desktop";
                    a->click();
                    CHECK(readFile(path).contains("Exec=orca"));
                    a->click();
                    CHECK(!QFile::exists(path));
                }
            }
            if (key == "calls") {
                click("Copy link");
                CHECK(qApp->clipboard()->text().startsWith("https://meet.jit.si/Dana-"));
            }
            if (key == "sharing" || key == "mirror") {
                auto opt = w.findChild<QCheckBox *>();
                CHECK(opt && opt->isChecked());
            }
            if (key == "passwords") {
                click("Check Brave integration");
                CHECK(w.state->text().contains("Brave"));
            }
            if (key == "messages")
                CHECK(button("Android · Google Messages"));
            if (key == "bluetooth")
                CHECK(button("Receive settings"));
            if (key == "music")
                CHECK(button("Artist / Album"));
            if (key == "dvd")
                CHECK(button("DVD"));
            if (key == "podcasts")
                CHECK(button("Resume"));
            if (key == "memos")
                CHECK(button("Transcribe excerpt"));
            if (key == "migration")
                CHECK(button("Find nearby shares"));
            if (key == "profiles")
                CHECK(button("Assign to device"));
            if (key == "batch")
                CHECK(button("Select matching files"));
            if (key == "calculator" || key == "dictionary") {
                w.findChild<QLineEdit *>()->setText(key == "calculator" ? "sqrt(81)+3" : "water");
                click(key == "calculator" ? "=" : "Search");
                auto text = w.findChild<QPlainTextEdit *>();
                CHECK(QTest::qWaitFor([=] { return !text->toPlainText().isEmpty(); }, 6500));
                qInfo() << "RESULT" << text->toPlainText().left(150) << w.state->text();
                CHECK(key == "calculator" ? text->toPlainText() == "12"
                                          : text->toPlainText().contains("ماء"));
            }
            if (key == "calendar" || key == "reminders") {
                auto line = w.findChild<QLineEdit *>();
                for (auto edit : w.findChildren<QLineEdit *>())
                    if (edit->placeholderText().contains("reminder"))
                        line = edit;
                line->setText("Dana event");
                click("Add");
                CHECK(!db().allKeys().filter("alerts/").isEmpty());
            }
            if (key == "assistant") {
                for (auto edit : w.findChildren<QLineEdit *>())
                    if (edit->placeholderText().contains("remind"))
                        edit->setText("remind 25 event");
                click("Send");
                CHECK(records("assistant").value(0).contains("scheduled"));
            }
            if (key == "journal") {
                auto edit = w.findChild<QTextEdit *>();
                edit->setPlainText("Dana يوميات");
                click("Save");
                CHECK(readFile(storage() + "/" + QDate::currentDate().toString(Qt::ISODate) + ".html")
                          .contains("Dana"));
            }
            if (key == "sticky") {
                w.findChild<QPlainTextEdit *>()->setPlainText("Dana sticky");
                CHECK(readFile(storage() + "/sticky-main") == "Dana sticky");
            }
            if (key == "terminal") {
                click("Split");
                click("New tab");
                CHECK(w.findChild<QTabWidget *>()->count() == 2);
            }
            if (key == "clock") {
                click("Start timer");
                CHECK(records("assistant").count() > 0);
            }
            if (key == "grapher") {
                CHECK(QTest::qWaitFor([] { return !QImage(storage() + "/plot.png").isNull(); }, 5000));
            }
            if (key == "hardware") {
                auto text = w.findChild<QPlainTextEdit *>();
                CHECK(QTest::qWaitFor([=] { return text->toPlainText().contains("Linux"); }, 6000));
            }
            if (key == "shortcuts") {
                click("Save");
                CHECK(!records("workflows").isEmpty());
            }
            if (key == "activity")
                CHECK(w.findChild<QListWidget *>()->count() > 5);
            if (key == "photos")
                CHECK(w.findChild<QListWidget *>()->count() >= 1);
            if (key == "editor") {
                auto text = w.findChild<QTextEdit *>();
                text->insertPlainText("عربي Dana");
                CHECK(text->toPlainText().contains("عربي"));
                text->document()->setModified(false);
            }
        }
    }
    qInfo() << "SUITE-CHECKS" << passed << "FAILURES" << bad;
    return bad ? 1 : 0;
}
