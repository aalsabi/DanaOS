#include <QRadioButton>
#include "native.hpp"
#include "power.hpp"
#include "region.hpp"
#include "../kit/languages.hpp"
#include "../kit/flatlaunch.hpp"
#include "appearance.hpp"
#include "labels.hpp"
#include "Calculator.hpp"
#include "../shell/CommandSymbol.hpp"
#include "../shell/InstallStamp.hpp"
#include "../compat/actions.hpp"
#include "Notifications.hpp"
#include <QtTest>
using namespace DK;
class NativeTests : public QObject {
    Q_OBJECT
    QTemporaryDir root;
  private slots:
    void initTestCase() {
        QVERIFY(root.isValid());
        qputenv("XDG_CACHE_HOME", root.path().toUtf8());
        qputenv("XDG_DATA_HOME", root.path().toUtf8());
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, root.path());
        qputenv("XDG_CONFIG_HOME", root.path().toUtf8());
        qputenv("XDG_STATE_HOME", root.path().toUtf8());
        QVERIFY(QDir().mkpath(root.filePath("danaos")));
        QFile f(root.filePath("danaos/settings.json"));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(R"({"unrelated":42,"language":"en"})");
        f.close();
        installThemeWatch();
    }
    void externalCommandSymbols() {
        auto draw = [](QString key, QColor ink) {
            QImage image(20, 20, QImage::Format_ARGB32_Premultiplied);
            image.fill(Qt::transparent);
            QPainter painter(&image);
            paintCommandSymbol(&painter, QPoint(10, 10), ink, key);
            painter.end();
            return image;
        };
        const auto blank = draw("unknown", Qt::black);
        QCOMPARE(blank, draw("", Qt::black));
        for (const auto &key : {"newTab", "newWindow", "privateWindow", "find", "history", "bookmarks",
                                "zoomIn", "zoomOut", "back", "forward", "downloads", "reload"}) {
            QVERIFY(draw(key, Qt::black) != blank);
            QVERIFY(draw(key, Qt::black) != draw(key, Qt::white));
        }
        QVERIFY(draw("zoomIn", Qt::black) != draw("zoomOut", Qt::black));
        QVERIFY(draw("back", Qt::black) != draw("forward", Qt::black));
    }
    void installationRootReplaced() {
        QTemporaryDir data;
        auto base = data.filePath("flatpak");
        QVERIFY(QDir().mkpath(base));
        const auto empty = installStamp(base);
        QCOMPARE(empty, installStamp(base));
        QVERIFY(QDir().rename(base, data.filePath("old")));
        QVERIFY(QDir().mkpath(base));
        const auto mounted = installStamp(base);
        QVERIFY(mounted != empty);
        QFile change(base + "/.changed");
        QVERIFY(change.open(QIODevice::WriteOnly));
        change.close();
        const auto installed = installStamp(base);
        QVERIFY(installed != mounted);
        QCOMPARE(installed, installStamp(base));
    }
    void menuLayerFocus() {
        QJsonObject old{{"id", 11}, {"app", "org.example.Paper"}, {"pid", 22}, {"active", true}};
        auto inactive = old;
        inactive["active"] = false;
        QJsonObject state{{"windows", QJsonArray{inactive}}, {"inhibited", false}};
        QVERIFY(Actions::holdsMenu(old, state));
        state["inhibited"] = true;
        QVERIFY(!Actions::holdsMenu(old, state));
        state["inhibited"] = false;
        auto alternate = old;
        alternate["id"] = 42;
        state["windows"] = QJsonArray{inactive, alternate};
        QVERIFY(!Actions::holdsMenu(old, state));
        inactive["pid"] = 333;
        state["windows"] = QJsonArray{inactive};
        QVERIFY(!Actions::holdsMenu(old, state));
        state["windows"] = QJsonArray{};
        QVERIFY(!Actions::holdsMenu(old, state));
    }
    void menuFocus() {
        QJsonObject active{{"app", "org.example.Paper"}, {"pid", 90}, {"id", 7}, {"active", true}};
        QJsonObject state{{"windows", QJsonArray{active}}, {"inhibited", false}};
        auto next = Actions::focus(active, state);
        QCOMPARE(next["pid"].toInt(), 90);
        QCOMPARE(next["xid"].toInt(), 0);
        QVERIFY(!active.contains("xid"));
        active["xid"] = 651;
        QVERIFY(Actions::focus(active, state).isEmpty());
        active["menuPid"] = 91;
        QCOMPARE(Actions::focus(active, state)["pid"].toInt(), 91);
        state["inhibited"] = true;
        QVERIFY(Actions::focus(active, state).isEmpty());
        QVERIFY(Actions::focus(active, {}).isEmpty());
    }
    void onlineServices() {
        std::unique_ptr<Frame> w(utility(Dana::Tool::Settings, "services"));
        auto pages = w->findChild<QStackedWidget *>("settingsPages");
        QVERIFY(pages);
        QCOMPARE(pages->currentWidget()->objectName(), "services");
        for (auto key : {"icloud", "drive", "wallet", "applepay"}) {
            auto control = w->findChild<QPushButton *>("service." + QString(key));
            QVERIFY(control);
            auto url = control->property("target").toUrl();
            QCOMPARE(url.scheme(), "https");
            QVERIFY(QStringList({"www.icloud.com", "drive.google.com", "wallet.google.com",
                                 "support.apple.com"})
                        .contains(url.host()));
            QVERIFY(url.userInfo().isEmpty());
        }
        auto drive = w->findChild<QComboBox *>("cloudDrives");
        QVERIFY(drive);
        QVERIFY(!w->findChild<QPushButton *>("backupToDrive")->isEnabled());
        QVERIFY(!w->findChild<QPushButton *>("downloadDrive")->isEnabled());
    }
    void cloudServices() {
        std::unique_ptr<Frame> w(utility(Dana::Tool::Settings, "sync"));
        auto pages = w->findChild<QStackedWidget *>("settingsPages");
        QCOMPARE(pages->currentWidget()->objectName(), "sync");
        auto provider = w->findChild<QComboBox *>("cloudMode");
        QVERIFY(provider && provider->isEnabled() && provider->count() == 2);
        auto location = w->findChild<QLabel *>("cloudLocation");
        QVERIFY(location && location->text().contains("DanaOS-Google/Sync"));
        provider->setCurrentIndex(1);
        QVERIFY(location->text().contains("DanaOS/Sync"));
        auto sync = w->findChild<QCheckBox *>("cloudAutomatic");
        QVERIFY(sync && !sync->isChecked() && !sync->isEnabled());
        auto once = w->findChild<QPushButton *>("cloudOnce");
        QVERIFY(once && !once->isEnabled());
        QVERIFY(w->findChild<QPushButton *>("cloudConnect"));
        auto wallet = w->findChild<QPushButton *>("route.wallet");
        QVERIFY(wallet);
        wallet->click();
        QCOMPARE(pages->currentWidget()->objectName(), "wallet");
        for (auto host : {"applepaydemo.apple.com", "developers.google.com"}) {
            auto btn = w->findChild<QPushButton *>(QString("demo.") + host);
            QVERIFY(btn);
            auto url = btn->property("target").toUrl();
            QCOMPARE(url.scheme(), "https");
            QCOMPARE(url.host(), QString(host));
        }
        auto url = w->findChild<QLineEdit *>("merchantUrl");
        auto open = w->findChild<QPushButton *>("merchantOpen");
        QVERIFY(url && open && !open->isEnabled());
        for (auto bad :
             {"http://shop.example/", "file:///etc/hosts", "https://shop.example@other.example/",
              "https://user:pass@shop.example/", "https://localhost/", "https://shop.example:8000/",
              "javascript:void(0)", "https://shop.example/ bad", "https://127.0.0.1/"}) {
            url->setText(bad);
            QVERIFY2(!open->isEnabled(), bad);
        }
        url->setText("https://shop.example/order?id=123");
        QVERIFY(open->isEnabled());
        auto prefer = w->findChild<QComboBox *>("walletPreference");
        QVERIFY(prefer);
        prefer->setCurrentIndex(1);
        std::unique_ptr<Frame> other(utility(Dana::Tool::Settings, "wallet"));
        QCOMPARE(other->findChild<QComboBox *>("walletPreference")->currentIndex(), 1);
        QVERIFY(other->findChild<QLineEdit *>("merchantUrl")->text().isEmpty());
    }
    void settingsDetailHistory() {
        std::unique_ptr<Frame> w(utility(Dana::Tool::Settings, "general"));
        auto side = w->findChild<QListWidget *>("settingsSidebar");
        auto stack = w->findChild<QStackedWidget *>("settingsPages");
        auto search = w->findChild<QLineEdit *>("settingsSearch");
        auto back = w->findChild<QToolButton *>("settingsBack");
        QVERIFY(side && stack && search && back);
        w->findChild<QPushButton *>("route.system")->click();
        QCOMPARE(stack->currentWidget()->objectName(), "system");
        QVERIFY(side->currentItem() && !side->currentItem()->isHidden());
        QCOMPARE(side->currentItem()->data(Qt::UserRole).toString(), "general");
        search->setText("keyboard shortcuts");
        QCOMPARE(stack->currentWidget()->objectName(), "shortcuts");
        search->clear();
        QCOMPARE(side->currentItem()->data(Qt::UserRole).toString(), "keyboard");
        back->click();
        QCOMPARE(stack->currentWidget()->objectName(), "system");
        search->setText("مظهر الأيقونات");
        QCOMPARE(stack->currentWidget()->objectName(), "appearance");
    }
    void arabicPlaces() {
        QTemporaryDir home;
        auto old = qgetenv("HOME");
        auto restore = qScopeGuard([&] {
            qputenv("HOME", old);
            prefs().setValue("arabic", false);
            applyTheme();
        });
        qputenv("HOME", home.path().toUtf8());
        QDir local(home.path());
        for (auto name : {"Desktop", "Downloads", "Documents", "Pictures", "Public", "Templates",
                          "Videos", "Music", "Other/Desktop"})
            QVERIFY(local.mkpath(name));
        prefs().setValue("arabic", true);
        applyTheme();
        std::unique_ptr<Frame> w(files(home.path()));
        w->show();
        auto list = w->findChild<QListView *>("fileView");
        QVERIFY(list);
        auto model = qobject_cast<QFileSystemModel *>(list->model());
        QVERIFY(model);
        QTRY_VERIFY(model->rowCount(list->rootIndex()) >= 9);
        auto row = model->index(home.filePath("Desktop"));
        QCOMPARE(row.data().toString(), "سطح المكتب");
        auto badge = [](const QModelIndex &index) {
            return qvariant_cast<QIcon>(index.data(Qt::DecorationRole)).pixmap(64).toImage();
        };
        QVERIFY(!badge(row).isNull());
        QVERIFY(badge(row) != badge(model->index(home.filePath("Music"))));
        QCOMPARE(row.data(Qt::EditRole).toString(), "Desktop");
        QCOMPARE(model->filePath(row), home.filePath("Desktop"));
        QCOMPARE(model->index(home.filePath("Music")).data().toString(), "الموسيقى");
        QCOMPARE(model->index(home.filePath("Videos")).data().toString(), "الفيديوهات");
        QCOMPARE(model->index(home.filePath("Templates")).data().toString(), "القوالب");
        QCOMPARE(model->index(home.filePath("Public")).data().toString(), "المشترك");
        auto side = w->findChild<QListWidget *>();
        QVERIFY(side && !side->findItems("المستندات", Qt::MatchExactly).isEmpty());
        auto filter = w->findChild<QLineEdit *>("filesSearch");
        QVERIFY(filter);
        filter->setText("المكتب");
        QTRY_COMPARE_WITH_TIMEOUT(model->rowCount(list->rootIndex()), 1, 600);
        QCOMPARE(model->index(0, 0, list->rootIndex()).data().toString(), "سطح المكتب");
        filter->clear();
        QTRY_VERIFY(model->rowCount(list->rootIndex()) >= 9);
        std::unique_ptr<Frame> another(files(home.filePath("Other")));
        auto nested = another->findChild<QListView *>("fileView");
        QTRY_COMPARE(nested->model()->rowCount(nested->rootIndex()), 1);
        QCOMPARE(nested->model()->index(0, 0, nested->rootIndex()).data().toString(), "Desktop");
        std::unique_ptr<Frame> docs(files(home.filePath("Documents")));
        QCOMPARE(docs->windowTitle(), "المستندات");
        prefs().setValue("arabic", false);
        applyTheme();
        QCOMPARE(model->index(home.filePath("Desktop")).data().toString(), "Desktop");
        QVERIFY(local.exists("Desktop"));
    }
    void arabicAppAliases() {
        auto cleanup = qScopeGuard([] {
            prefs().remove("arabicAppNames");
            prefs().setValue("arabic", false);
            notifySettings();
        });
        QVERIFY(QDir().mkpath(root.filePath("applications")));
        QString id = "org.example.demo.desktop";
        QFile demo(root.filePath("applications/" + id));
        QVERIFY(demo.open(QIODevice::WriteOnly));
        demo.write("[Desktop Entry]\nType=Application\nName=Demo\nName[ar]=تجربة\nExec=/bin/true\n");
        demo.close();
        prefs().setValue("arabic", true);
        notifySettings();
        std::unique_ptr<Frame> w(utility(Dana::Tool::Settings, "appnames"));
        auto apps = w->findChild<QComboBox *>("aliasList");
        auto name = w->findChild<QLineEdit *>("aliasEdit");
        auto save = w->findChild<QAbstractButton *>("aliasSave");
        auto reset = w->findChild<QAbstractButton *>("aliasReset");
        QVERIFY(apps && name && save && reset);
        QVERIFY(apps->findData(id) >= 0);
        apps->setCurrentIndex(apps->findData(id));
        QCOMPARE(apps->currentText(), "تجربة");
        name->setText("  اختبار   تطبيق  ");
        save->click();
        QCOMPARE(apps->currentText(), "اختبار تطبيق");
        auto exported = [this] {
            QFile f(root.filePath("danaos/settings.json"));
            if (!f.open(QIODevice::ReadOnly))
                return QJsonArray{};
            return QJsonDocument::fromJson(f.readAll()).object()["arabicAppNames"].toArray();
        };
        QCOMPARE(exported(), QJsonArray{id + "=اختبار تطبيق"});
        reset->click();
        QVERIFY(exported().isEmpty());
        QCOMPARE(apps->currentText(), "تجربة");
        QVERIFY(demo.open(QIODevice::ReadOnly));
        QVERIFY(demo.readAll().contains("Exec=/bin/true"));
    }
    void appearanceOptions() {
        QVERIFY(inNightPeriod(QTime(19, 0), QTime(19, 0), QTime(7, 0)));
        QVERIFY(inNightPeriod(QTime(0, 1), QTime(19, 0), QTime(7, 0)));
        QVERIFY(!inNightPeriod(QTime(7, 0), QTime(19, 0), QTime(7, 0)));
        QVERIFY(!inNightPeriod(QTime(7, 0), QTime(5, 0), QTime(5, 0)));
        QVERIFY(inNightPeriod(QTime(12, 0), QTime(10, 0), QTime(14, 0)));
        auto cleanup = qScopeGuard([] {
            for (auto key : {"autoAppearance", "dark", "darkStart", "darkEnd", "textHighlight",
                             "iconVariant", "tintWindows", "scrollClick", "scrollBars", "iconStyle"})
                prefs().remove(key);
            notifySettings();
        });
        std::unique_ptr<Frame> w(utility(Dana::Tool::Settings, "appearance"));
        auto windowStyle = w->findChild<QCheckBox *>("autoWindowStyle");
        QVERIFY(windowStyle && windowStyle->isChecked());
        windowStyle->click();
        QVERIFY(!prefs().value("autoWindowStyle", true).toBool());
        windowStyle->click();
        QVERIFY(prefs().value("autoWindowStyle").toBool());
        prefs().remove("autoWindowStyle");
        auto automatic = w->findChild<QToolButton *>("appearance.2");
        QVERIFY(automatic);
        automatic->click();
        QVERIFY(prefs().value("autoAppearance").toBool());
        auto start = w->findChild<QTimeEdit *>("darkStart");
        auto end = w->findChild<QTimeEdit *>("darkEnd");
        QVERIFY(start && end);
        start->setTime(QTime::currentTime().addSecs(-3600));
        end->setTime(QTime::currentTime().addSecs(3600));
        QVERIFY(dark());
        start->setTime(QTime::currentTime().addSecs(600));
        QVERIFY(!dark());
        w->findChild<QToolButton *>("appearance.1")->click();
        QVERIFY(dark() && !prefs().value("autoAppearance").toBool());
        auto tint = w->findChild<QCheckBox *>("tintWindows");
        auto highlight = w->findChild<QComboBox *>("textHighlight");
        auto variant = w->findChild<QComboBox *>("iconVariant");
        auto bars = w->findChild<QComboBox *>("scrollBars");
        auto jump = w->findChild<QComboBox *>("scrollClick");
        QVERIFY(tint && highlight && variant && bars && jump);
        highlight->setCurrentIndex(highlight->findData("violet"));
        QCOMPARE(prefs().value("textHighlight").toString(), "violet");
        w->findChild<QToolButton *>("icon.clear")->click();
        variant->setCurrentIndex(variant->findData("light"));
        auto light = glyph("Apps", 128).pixmap(128).toImage();
        variant->setCurrentIndex(variant->findData("dark"));
        QVERIFY(light != glyph("Apps", 128).pixmap(128).toImage());
        QScrollBar scroll;
        bars->setCurrentIndex(bars->findData("scroll"));
        QVERIFY(scroll.graphicsEffect());
        bars->setCurrentIndex(bars->findData("always"));
        QVERIFY(!scroll.graphicsEffect());
        jump->setCurrentIndex(jump->findData("position"));
        QVERIFY(qApp->style()->styleHint(QStyle::SH_ScrollBar_LeftClickAbsolutePosition));
    }
    void freshlyInstalledFlatpakIcons() {
        TileTheme theme;
        const auto dir = root.filePath("flatpak/exports/share/icons/hicolor/128x128/apps");
        QVERIFY(QDir().mkpath(dir));
        const QString id = "org.example.Fresh";
        QVERIFY(theme.render(id, {}).isNull());
        QImage source(128, 128, QImage::Format_ARGB32);
        source.fill(QColor("#7823cb"));
        QVERIFY(source.save(dir + "/" + id + ".png"));
        QVERIFY(!theme.render(id + ".desktop", {}).isNull());
        QVERIFY(theme.render("other/../" + id, {}).isNull());
        theme.enabled = false;
        QCOMPARE(theme.render(id, {}).toImage().pixelColor(30, 30), source.pixelColor(30, 30));
        theme.enabled = true;
        const QMap<QString, QString> windows{
            {"google-chrome", "com.google.Chrome"}, {"brave-browser", "com.brave.Browser"},
            {"microsoft-edge", "com.microsoft.Edge"}, {"Code", "com.visualstudio.code"},
            {"codium", "com.vscodium.codium"}};
        for (auto it = windows.cbegin(); it != windows.cend(); ++it) {
            source.fill(QColor::fromHsv(qHash(it.key()) % 360, 200, 210));
            QVERIFY(source.save(dir + "/" + it.value() + ".png"));
            const auto tile = theme.render(it.key(), {});
            QVERIFY2(!tile.isNull(), qPrintable(it.key()));
            QCOMPARE(tile.toImage(), theme.render(it.value(), {}).toImage());
            QCOMPARE(QString::fromStdString(DanaNames::arabic(it.key().toLower().toStdString())),
                     QString::fromStdString(DanaNames::arabic(it.value().toLower().toStdString())));
            QVERIFY(!DanaNames::arabic(it.value().toLower().toStdString()).empty());
        }
        QVERIFY(theme.render("example.brave-browser", {}).isNull());
        QCOMPARE(appTitle("brave-browser"), QString("Brave"));
        QCOMPARE(appTitle("microsoft-edge"), QString("Microsoft Edge"));
        QCOMPARE(appTitle("Code"), QString("Visual Studio Code"));
        QCOMPARE(appTitle("codium"), QString("VSCodium"));
        const auto clock = theme.render("org.gnome.clocks", {});
        QVERIFY(!clock.isNull());
        QVERIFY(!theme.render("Electron", {}).isNull());
        QVERIFY(theme.render("Electron", {}).toImage() != clock.toImage());
        QVERIFY(clock.toImage() != theme.render("org.kde.kcalc", {}).toImage());
    }
    void iconStylesAndAccent() {
        std::unique_ptr<Frame> w(utility(Dana::Tool::Settings, "appearance"));
        auto before = qApp->palette().highlight().color();
        auto accent = w->findChild<QToolButton *>("accent.violet");
        auto tint = w->findChild<QSlider *>("glassTint");
        QVERIFY(accent && tint);
        accent->click();
        QVERIFY(qApp->palette().highlight().color() != before);
        tint->setValue(76);
        QFile data(root.filePath("danaos/settings.json"));
        QVERIFY(data.open(QIODevice::ReadOnly));
        QCOMPARE(QJsonDocument::fromJson(data.readAll()).object()["glassTint"].toDouble(), .76);
        QSet<QByteArray> variants;
        for (auto style : {"default", "dark", "clear", "tinted"}) {
            auto b = w->findChild<QToolButton *>(QString("icon.") + style);
            QVERIFY(b);
            b->click();
            QSet<QByteArray> shapes;
            for (auto key :
                 {"Delver", "Apps", "Settings", "Notes", "Capture", "Camera", "Preview", "Software", "Disks"}) {
                auto img = glyph(key, 128).pixmap(128).toImage();
                auto cached = QImage(root.filePath(QString("danaos/icons/org.danaos.%1.png").arg(key)));
                QVERIFY2(!cached.isNull(), key);
                // Compare all pixels at the 8-bit precision stored in the launcher PNG.
                QCOMPARE(cached.convertToFormat(QImage::Format_ARGB32_Premultiplied),
                         img.convertToFormat(QImage::Format_ARGB32_Premultiplied));
                QVERIFY(img.pixelColor(0, 0).alpha() == 0 && img.pixelColor(64, 64).alpha() > 0);
                auto digest = QCryptographicHash::hash(
                    QByteArrayView((const char *)img.constBits(), img.sizeInBytes()),
                    QCryptographicHash::Sha256);
                shapes.insert(digest);
                if (QString(key) == "Settings")
                    variants.insert(digest);
            }
            QCOMPARE(shapes.size(), 9);
        }
        QCOMPARE(variants.size(), 4);
        QSet<QByteArray> terminals;
        for (const auto id : {"Terminal", "TerminalClient", "TerminalServer"}) {
            QFile icon(root.filePath(QString("danaos/icons/org.danaos.%1.png").arg(id)));
            QVERIFY(icon.open(QIODevice::ReadOnly));
            terminals.insert(icon.readAll());
        }
        QCOMPARE(terminals.size(), 3);
        for (auto key : {"glassTint", "iconStyle", "accent"})
            prefs().remove(key);
        notifySettings();
    }
    void bundledAppDefaults() {
        std::unique_ptr<Frame> w(utility(Dana::Tool::Settings, "applications"));
        auto pages = w->findChild<QStackedWidget *>("settingsPages");
        QCOMPARE(pages->currentWidget()->objectName(), "applications");
        auto counts = w->findChild<QCheckBox *>("notesCounts");
        auto wrap = w->findChild<QCheckBox *>("notesWrap");
        auto delay = w->findChild<QSpinBox *>("captureSeconds");
        auto folders = w->findChild<QCheckBox *>("filesList");
        QVERIFY(counts && wrap && delay && folders);
        counts->setChecked(false);
        wrap->setChecked(false);
        folders->setChecked(true);
        delay->setValue(7);
        std::unique_ptr<Frame> n(note({}));
        QVERIFY(n->findChild<QLabel *>("counts")->isHidden());
        QCOMPARE(n->editor->lineWrapMode(), QPlainTextEdit::NoWrap);
        std::unique_ptr<Frame> d(files(root.path()));
        auto browser = d->findChild<QListView *>("fileView");
        QVERIFY(browser);
        QCOMPARE(browser->viewMode(), QListView::ListMode);
        std::unique_ptr<Frame> capture(utility(Dana::Tool::Capture, {}));
        auto timer = capture->findChild<QSpinBox *>("captureTimer");
        QVERIFY(timer && timer->value() == 7);
        auto size = w->findChild<QCheckBox *>("actualSize");
        QVERIFY(size);
        size->setChecked(true);
        QImage sample(1600, 100, QImage::Format_RGB32);
        sample.fill(Qt::blue);
        auto im = root.filePath("preview-large.png");
        QVERIFY(sample.save(im));
        std::unique_ptr<Frame> preview(utility(Dana::Tool::Preview, im));
        auto zoom = preview->findChild<QSpinBox *>();
        QVERIFY(zoom && zoom->value() == 100);
        for (auto key : {"notesCounts", "notesWrap", "filesList", "captureSeconds", "actualSize"})
            prefs().remove(key);
    }
    void previewStart() {
        std::unique_ptr<Frame> w(utility(Dana::Tool::Preview, {}));
        auto open = w->findChild<QAction *>("file.open");
        QVERIFY(open && open->isEnabled());
        QVERIFY(w->findChild<QPushButton *>("previewOpen"));
        w->show();
        QTest::qWait(80);
        auto welcome = w->findChild<QFrame *>("start");
        QVERIFY(welcome);
        auto first = welcome->findChildren<QLabel *>();
        QVERIFY(!first.isEmpty());
        QVERIFY(first.front()->geometry().top() > welcome->height() / 8);
        for (auto line : first)
            if (line->wordWrap())
                QVERIFY(line->height() >= line->heightForWidth(line->width()));
    }
    void maintenancePanels() {
        std::unique_ptr<Frame> w(utility(Dana::Tool::Settings, "updates"));
        for (const auto id : {"checkOnline","danaUpdate","danaRestore","deviceFirmware","applyUpgrade","passwordDialog","createAccount",
                              "manageConnections","pairDevice"})
            QVERIFY2(w->findChild<QPushButton *>(id), id);
        QVERIFY(!w->findChild<QPushButton *>("applyUpgrade")->isEnabled());
        QVERIFY(w->findChild<QCheckBox *>("danaAutomatic"));
        QVERIFY(w->findChild<QLabel *>("danaCheckpoint"));
        QVERIFY(w->findChild<QPlainTextEdit *>("connectionDetails"));
        auto profiles = w->findChild<QComboBox *>("networkProfiles");
        QVERIFY(profiles);
        auto network = profiles->parentWidget();
        while (network && network->objectName() != "network")
            network = network->parentWidget();
        QVERIFY(network);
        QCOMPARE(network->findChildren<QComboBox *>().size(), 1);
        std::unique_ptr<Frame> setup(utility(Dana::Tool::Settings, "install"));
        auto go = setup->findChild<QPushButton *>("installConfirm");
        QVERIFY(go && !go->isEnabled());
        QVERIFY(setup->findChild<QCheckBox *>("manualLayout"));
        QVERIFY(setup->findChild<QCheckBox *>("useLuks"));
        QVERIFY(setup->findChild<QRadioButton *>("installAlongside"));
        auto erase = setup->findChild<QRadioButton *>("eraseDisk");
        QVERIFY(erase && !erase->isChecked());
        QVERIFY(setup->findChild<QPushButton *>("partitionEditor"));
        QVERIFY(!setup->findChild<QCheckBox *>("backupConfirmed")->isChecked());
        QCOMPARE(setup->findChild<QSpinBox *>("reserveGiB")->minimum(),16);
        QVERIFY(setup->findChild<QSpinBox *>("homeGiB"));
        QVERIFY(setup->findChild<QLabel *>("secureBootState"));
        auto pass = setup->findChild<QLineEdit *>("diskSecret");
        QVERIFY(pass && pass->echoMode() == QLineEdit::Password);
        prefs().setValue("arabic",true);
        applyTheme();
        QDialogButtonBox buttons(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
        QCOMPARE(buttons.button(QDialogButtonBox::Cancel)->text(), QString("إلغاء"));
        prefs().setValue("arabic",false);
        applyTheme();
        QVERIFY(setup->findChild<QLineEdit *>("installSecret")->echoMode() == QLineEdit::Password);
    }
    void arabicMenuDateAndTimeZone() {
        prefs().remove("region");
        prefs().remove("dateFormat");
        prefs().setValue("arabic", true);
        prefs().setValue("menuDate", true);
        applyTheme();
        auto stamp = QDateTime(QDate(2026,12,28),QTime(13,45));
        auto text = RegionFormats().dateTime(stamp,true);
        QVERIFY2(text.contains("الاثنين") && text.contains("ديسمبر"), qPrintable(text));
        std::unique_ptr<Frame> w(utility(Dana::Tool::Settings,"datetime"));
        auto zones = w->findChild<QComboBox *>("timeZone");
        QVERIFY(zones && zones->findData("Asia/Riyadh") >= 0 && zones->count() > 100);
        QVERIFY(w->findChild<QPushButton *>("applyTimeZone"));
        QVERIFY(w->findChild<QPushButton *>("enableNetworkTime"));
        prefs().setValue("region", "en_US");
        QCOMPARE(RegionFormats().locale.language(), QLocale::English);
        prefs().remove("region");
        prefs().setValue("arabic", false);
        applyTheme();
    }
    void languageAndRegion() {
        prefs().setValue("arabic", false);
        prefs().setValue("region", "ar_SA");
        applyTheme();
        QVERIFY(!rtl());
        std::unique_ptr<Frame> w(utility(Dana::Tool::Settings, "language"));
        auto pane = w->findChild<QScrollArea *>("language");
        QVERIFY(pane);
        auto list = pane->findChild<QListWidget *>("preferredLanguages");
        QVERIFY(list && list->count() >= 2);
        auto combo = [=](const char *id) { return pane->findChild<QComboBox *>(id); };
        auto region = combo("region");
        QVERIFY(region && region->count() > 200);
        QCOMPARE(region->currentData().toString(), "ar_SA");
        auto preview = pane->findChild<QLabel *>("formatPreview");
        QVERIFY(preview);
        QString original = preview->text();
        region->setCurrentIndex(region->findData("en_US"));
        QVERIFY(preview->text() != original);
        QCOMPARE(QLocale().territory(), QLocale::UnitedStates);
        QCOMPARE(combo("temperature")->currentData().toString(), "F");
        QCOMPARE(combo("measurement")->currentData().toString(), "US");
        for (auto id :
             {"calendar", "temperature", "measurement", "firstDay", "dateFormat", "numberFormat"}) {
            auto field = combo(id);
            QVERIFY(field && field->count() >= 2);
            auto before = preview->text();
            field->setCurrentIndex((field->currentIndex() + 1) % field->count());
            QVERIFY2(before != preview->text(), id);
            QCOMPARE(prefs().value(id).toString(), field->currentData().toString());
        }
        auto up = pane->findChild<QToolButton *>("languageUp");
        auto del = pane->findChild<QToolButton *>("languageRemove");
        QVERIFY(up && del);
        list->setCurrentRow(1);
        up->click();
        QVERIFY(rtl());
        QCOMPARE(prefs().value("preferredLanguages").toStringList().first(), "ar");
        del->click();
        QVERIFY(!rtl());
        QCOMPARE(list->count(), 1);
        QVERIFY(!del->isEnabled());
        pane->findChild<QPushButton *>("resetFormats")->click();
        for (auto id :
             {"calendar", "temperature", "measurement", "firstDay", "dateFormat", "numberFormat"})
            QVERIFY(!prefs().contains(id));
        prefs().remove("region");
        prefs().remove("preferredLanguages");
        applyTheme();
    }
    void textAndDate() {
        prefs().setValue("region", "ar_SA");
        prefs().setValue("calendar", "islamic-civil");
        prefs().setValue("hijriAdjustment", 9);
        QCOMPARE(RegionFormats().adjustment, 0);
        std::unique_ptr<Frame> w(utility(Dana::Tool::Settings, "language"));
        auto pane = w->findChild<QScrollArea *>("language");
        QVERIFY(pane);
        auto adj = pane->findChild<QComboBox *>("dateAdjustment");
        auto cal = pane->findChild<QComboBox *>("calendar");
        QVERIFY(adj && cal);
        QCOMPARE(adj->count(), 3);
        QCalendarWidget month;
        const QDate dec(2026, 12, 31);
        for (int offset : {1, -1, 0, 1}) {
            adj->setCurrentIndex(adj->findData(offset));
            auto formats = RegionFormats();
            QCOMPARE(formats.adjustment, offset);
            formats.configureCalendar(month, dec);
            QCOMPARE(month.selectedDate(), dec.addDays(offset));
            QCOMPARE(month.firstDayOfWeek(), Qt::DayOfWeek((formats.firstDay + offset + 6) % 7 + 1));
        }
        cal->setCurrentIndex(cal->findData("gregorian"));
        QCOMPARE(adj->currentData().toInt(), 0);
        adj->setCurrentIndex(adj->findData(-1));
        QCOMPARE(RegionFormats().displayed(QDate(2027, 1, 1)), dec);
        cal->setCurrentIndex(cal->findData("persian"));
        QCOMPARE(adj->currentData().toInt(), 0);
        cal->setCurrentIndex(cal->findData("islamic-civil"));
        QCOMPARE(adj->currentData().toInt(), 1);
        pane->findChild<QPushButton *>("resetFormats")->click();
        QVERIFY(!prefs().contains("hijriAdjustment"));
        QVERIFY(!prefs().contains("gregorianAdjustment"));
        auto on = pane->findChild<QCheckBox *>("liveText");
        QVERIFY(on && on->isChecked());
        on->click();
        QVERIFY(!prefs().value("liveText").toBool());
        on->click();
        QVERIFY(pane->findChild<QPushButton *>("openTranslate"));
        for (const QString code : {"en", "ar"}) {
            QImage img(1024, 180, QImage::Format_RGB32);
            img.fill(Qt::white);
            QPainter paint(&img);
            QFont font("DejaVu Sans");
            font.setPixelSize(50);
            paint.setFont(font);
            paint.drawText(img.rect(), Qt::AlignCenter,
                           code == "en" ? QString("The weather is beautiful today.")
                                        : QString("صباح الخير، كيف حالك اليوم؟"));
            paint.end();
            auto path = root.filePath(code + ".png");
            QVERIFY(img.save(path));
            std::unique_ptr<Frame> preview(utility(Dana::Tool::Preview, path));
            QVERIFY(preview->findChild<QPushButton *>("recognizeText"));
            QVERIFY(preview->findChild<QAction *>("view.liveText"));
        }
        prefs().remove("liveText");
        prefs().remove("region");
        applyTheme();
    }
    void calendarSelection() {
        RegionFormats formats;
        formats.locale = QLocale("ar_SA");
        formats.firstDay = Qt::Sunday;
        formats.calendar = QCalendar(QCalendar::System::IslamicCivil);
        QCalendarWidget cal;
        cal.setLayoutDirection(Qt::RightToLeft);
        auto grid = cal.findChild<QTableView *>();
        QVERIFY(grid);
        for (auto date : {QDate(2026, 12, 27), QDate::currentDate()}) {
            cal.setSelectedDate(date);
            formats.configureCalendar(cal, date);
            const auto parts = formats.calendar.partsFromDate(date);
            QCOMPARE(cal.selectedDate(), date);
            QCOMPARE(cal.monthShown(), parts.month);
            QCOMPARE(cal.yearShown(), parts.year);
            const auto cells = grid->selectionModel()->selectedIndexes();
            QCOMPARE(cells.size(), 1);
            QCOMPARE(formats.locale.toInt(cells.first().data().toString()), parts.day);
        }
    }
    void languageDefaultsAndApps() {
        prefs().setValue("region", "ar_SA");
        prefs().setValue("calendar", "islamic-civil");
        prefs().setValue("dateFormat", "yyyy-MM-dd");
        prefs().setValue("temperature", "F");
        prefs().setValue("measurement", "US");
        prefs().setValue("firstDay", 6);
        prefs().setValue("numberFormat", "en_US");
        auto fmt = RegionFormats();
        QCOMPARE(fmt.calendar.partsFromDate(QDate(2026, 12, 27)).year, 1448);
        QCOMPARE(fmt.firstDay, Qt::Saturday);
        QCOMPARE(fmt.degrees(0), QString("32 °F"));
        QCOMPARE(fmt.length(254), QString("10.0 in"));
        QCOMPARE(fmt.shortDate(QDate(2026, 12, 27)),
                 QLocale("ar_SA").toString(QDate(2026, 12, 27), u"yyyy-MM-dd",
                                           QCalendar(QCalendar::System::IslamicCivil)));
        prefs().setValue("preferredLanguages", QStringList{"fr", "en", "ar", "en", "invalid!"});
        prefs().setValue("appLanguages",
                         QStringList{"org.danaos.Notes=ar", "org.kde.kcalc=de", "bad=x\nfoo"});
        QCOMPARE(launchLanguages("org.kde.kcalc.desktop"), "de:fr:en:ar");
        QCOMPARE(launchLanguages("bad"), "fr:en:ar");
        QCOMPARE(messageLocale(launchLanguages("org.kde.kcalc.desktop")), "de_DE.UTF-8");
        QVERIFY(messageLocale("bad").isEmpty());
        for (QString name :
             {"com.google.Chrome", "com.brave.Browser", "com.microsoft.Edge", "org.chromium.Chromium"})
            QCOMPARE(flatpakArguments(name).last(), "--lang=fr");
        for (QString name : {"com.visualstudio.code", "com.vscodium.codium"})
            QCOMPARE(flatpakArguments(name).last(), "--locale=fr");
        QCOMPARE(flatpakArguments("org.test.Foo").last(), "org.test.Foo");
        auto id = qApp->desktopFileName();
        qApp->setDesktopFileName("org.danaos.Notes");
        applyTheme();
        QVERIFY(rtl());
        qApp->setDesktopFileName(id);
        applyTheme();
        QVERIFY(!rtl());
        std::unique_ptr<Frame> w(utility(Dana::Tool::Settings, "language"));
        auto pane = w->findChild<QScrollArea *>("language");
        QCOMPARE(pane->findChild<QComboBox *>("firstDay")->currentData().toInt(), 6);
        QCOMPARE(pane->findChild<QComboBox *>("calendar")->currentData().toString(), "islamic-civil");
        auto apps = pane->findChild<QListWidget *>("applicationLanguages");
        QVERIFY(apps && apps->count() == 3);
        apps->setCurrentRow(0);
        pane->findChild<QToolButton *>("appLanguageRemove")->click();
        QVERIFY(appLanguage(prefs(), "org.danaos.Notes").isEmpty());
        QCOMPARE(appLanguage(prefs(), "org.kde.kcalc"), "de");
        prefs().remove("appLanguages");
        for (auto id : {"region", "calendar", "temperature", "measurement", "firstDay", "dateFormat",
                        "numberFormat", "preferredLanguages"})
            prefs().remove(id);
        applyTheme();
    }
    void settingsRoutes() {
        for (bool ar : {false, true}) {
            prefs().setValue("arabic", ar);
            prefs().setValue("dark", ar);
            applyTheme();
            std::unique_ptr<Frame> w(utility(Dana::Tool::Settings, "general"));
            w->show();
            auto stack = w->findChild<QStackedWidget *>("settingsPages");
            auto side = w->findChild<QListWidget *>("settingsSidebar");
            QVERIFY(stack && side);
            QVERIFY(w->findChild<QPushButton *>("openMagnifier"));
            auto current = [&] { return stack->currentWidget()->objectName(); };
            auto shots = qEnvironmentVariable("DANA_SETTINGS_SHOTS");
            if (!shots.isEmpty()) {
                QTest::qWait(220);
                w->grab().save(shots + (ar ? "/general-ar.png" : "/general-en.png"));
            }
            QCOMPARE(current(), "general");
            if (ar)
                QCOMPARE(w->findChild<QToolButton *>("icon.clear")->text(), "شفاف");
            QVERIFY(stack->count() >= 35);
            auto back = w->findChild<QToolButton *>("settingsBack");
            auto next = w->findChild<QToolButton *>("settingsNext");
            QVERIFY(back && next);
            auto about = w->findChild<QPushButton *>("route.system");
            QVERIFY(about);
            about->click();
            QCOMPARE(current(), "system");
            const auto labels = stack->currentWidget()->findChildren<QLabel *>();
            QVERIFY(std::any_of(labels.cbegin(), labels.cend(), [ar](QLabel *title) {
                return title->text() == (ar ? "دانة" : "DanaOS");
            }));
            back->click();
            QCOMPARE(current(), "general");
            next->click();
            QCOMPARE(current(), "system");
            QSet<QString> seen;
            for (int i = 0; i < side->count(); i++) {
                if (side->item(i)->isHidden())
                    continue;
                side->setCurrentRow(i);
                QCOMPARE(current(), side->item(i)->data(Qt::UserRole).toString());
                seen.insert(current());
                if (!shots.isEmpty() &&
                    QStringList{"appnames", "language", "applications", "system", "shortcuts", "search",
                                "welcome", "privacy", "services", "network", "displays", "sound",
                                "appearance", "keyboard", "wallet", "sync"}
                        .contains(current())) {
                    QTest::qWait(160);
                    w->grab().save(shots + "/" + current() + (ar ? "-ar.png" : ".png"));
                }
            }
            for (auto b : w->findChildren<QPushButton *>()) {
                if (!b->objectName().startsWith("route."))
                    continue;
                b->click();
                QCOMPARE(current(), b->objectName().mid(6));
                seen.insert(current());
                if (!shots.isEmpty() &&
                    QStringList{"appnames", "language", "applications", "system", "shortcuts", "search",
                                "welcome", "privacy", "services", "network", "displays", "sound",
                                "appearance", "keyboard", "wallet", "sync"}
                        .contains(current())) {
                    QTest::qWait(160);
                    w->grab().save(shots + "/" + current() + (ar ? "-ar.png" : ".png"));
                }
            }
            for (int i = 0; i < stack->count(); i++)
                QVERIFY2(seen.contains(stack->widget(i)->objectName()),
                         qPrintable(stack->widget(i)->objectName()));
            auto find = w->findChild<QLineEdit *>("settingsSearch");
            find->setText("Bluetooth");
            QCOMPARE(current(), "bluetooth");
            find->setText("~~~");
            QVERIFY(stack->isHidden());
            find->clear();
            QVERIFY(!stack->isHidden());
        }
        prefs().setValue("arabic", false);
        prefs().setValue("dark", false);
        applyTheme();
    }
    void essentials() {
        std::unique_ptr<Frame> n(note({}));
        QVERIFY(n->findChild<QAction *>("edit.replaceAll"));
        auto input = n->findChild<QLineEdit *>("replaceText");
        QVERIFY(input);
        auto needle = n->findChild<QLineEdit *>("findText");
        QVERIFY(needle);
        n->editor->setPlainText("ab AB ab");
        needle->setText("ab");
        input->setText("abc");
        n->findChild<QAction *>("edit.replace")->trigger();
        n->findChild<QAction *>("edit.replaceAll")->trigger();
        QCOMPARE(n->editor->toPlainText(), "abc abc abc");
        n->editor->undo();
        QCOMPARE(n->editor->toPlainText(), "ab AB ab");
        std::unique_ptr<Frame> settings(utility(Dana::Tool::Settings, "devices"));
        for (auto name : {"screenX", "screenY", "networkProfiles", "pairedDevices", "accountList",
                          "settingsSearch"})
            QVERIFY2(settings->findChild<QWidget *>(name), name);
        auto search = settings->findChild<QLineEdit *>("settingsSearch");
        search->setText("Bluetooth");
        QCOMPARE(settings->findChild<QListWidget *>()->currentItem()->data(Qt::UserRole).toString(),
                 QString("bluetooth"));
        std::unique_ptr<Frame> capture(utility(Dana::Tool::Capture, {}));
        QVERIFY(capture->findChild<QCheckBox *>("copyCapture"));
        std::unique_ptr<Frame> store(utility(Dana::Tool::Software, {}));
        for (auto name : {"appDetails", "appUpdates", "appFilter"})
            QVERIFY2(store->findChild<QWidget *>(name), name);
        QTemporaryDir tmp;
        QImage img(42, 28, QImage::Format_ARGB32);
        img.fill(Qt::red);
        auto file = tmp.filePath("x.png");
        QVERIFY(img.save(file));
        std::unique_ptr<Frame> preview(utility(Dana::Tool::Preview, file));
        auto rotate = preview->findChild<QAction *>("view.rotate");
        QVERIFY(rotate);
        rotate->trigger();
        auto canvas = preview->findChild<QLabel *>("imageCanvas");
        QVERIFY(canvas);
        QVERIFY(canvas->pixmap().height() > canvas->pixmap().width());
        std::unique_ptr<Frame> browser(files(tmp.path()));
        QVERIFY(browser->findChild<QAction *>("go.volumeTrash"));
    }
    void arithmetic() {
        for (auto test : {"7*(8+4)", " 84.00 ", "-2+43*2", "(504/6)"})
            QCOMPARE(Dana::Calculator::solve(test).value_or(0), 84.);
        for (auto test : {"", "0/0", "1/0", "a", "(3", "4+", "1 2", "inf", "-nan", "1e9123",
                          "system('touch file')", "$HOME", "2%", "()", "2*(3+)"})
            QVERIFY(!Dana::Calculator::solve(test));
        QVERIFY(!Dana::Calculator::solve(std::string(60, '-') + "1"));
    }
    void editor() {
        auto path = root.filePath("رسالة 2026.txt");
        QString data = "أهلاً DanaOS\nوثيقة جديدة";
        std::unique_ptr<Frame> one(note({}));
        QVERIFY(!one->editor->document()->isModified());
        one->file = path;
        one->editor->insertPlainText(data);
        QVERIFY(one->editor->document()->isModified());
        QVERIFY(one->saveFile());
        QVERIFY(!one->editor->document()->isModified());
        std::unique_ptr<Frame> two(note(path));
        QCOMPARE(two->editor->toPlainText(), data);
        two->show();
        two->editor->moveCursor(QTextCursor::End);
        two->editor->insertPlainText("!");
        auto pos = two->editor->textCursor().position();
        QTimer::singleShot(40, two.get(), [] {
            if (auto box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget()))
                box->button(QMessageBox::Cancel)->click();
        });
        QVERIFY(!two->close());
        QVERIFY(two->isVisible());
        QCOMPARE(two->editor->textCursor().position(), pos);
        QCOMPARE(two->editor->toPlainText(), data + "!");
        QVERIFY(two->saveFile());
        QVERIFY(one->openFile(path));
        QCOMPARE(one->editor->toPlainText(), data + "!");
    }
    void draft() {
        std::unique_ptr<Frame> w(note({}));
        w->editor->insertPlainText("مسودة • notes");
        w->keepDraft();
        auto draft = w->draft;
        QVERIFY(QFileInfo::exists(draft));
        QVERIFY(!(QFileInfo(draft).permissions() & QFileDevice::ReadOther));
        w->file = root.filePath("final.txt");
        QVERIFY(w->saveFile());
        QVERIFY(!QFile::exists(draft));
    }
    void commandState() {
        std::unique_ptr<Frame> f(note({}));
        auto copy = f->findChild<QAction *>("edit.copy");
        QVERIFY(copy);
        QVERIFY(!copy->isEnabled());
        f->editor->setPlainText("one");
        f->editor->selectAll();
        QVERIFY(copy->isEnabled());
        copy->trigger();
        QCOMPARE(qApp->clipboard()->text(), QString("one"));
    }
    void geometry() {
        std::unique_ptr<Frame> f(note({}));
        f->show();
        QTest::qWait(20);
        auto before = f->size();
        QVERIFY(f->findChild<QAction *>("window.full"));
        f->findChild<QAction *>("window.full")->trigger();
        QVERIFY(f->isFullScreen());
        f->findChild<QAction *>("window.full")->trigger();
        QTRY_COMPARE(f->size(), before);
        f->findChild<QAction *>("window.minimize")->trigger();
        QVERIFY(f->isMinimized());
        f->showNormal();
        QVERIFY(!f->isMinimized());
    }
    void filesOnDisk() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QFile f(dir.filePath("نص.md"));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("test");
        f.close();
        std::unique_ptr<Frame> w(files(dir.path()));
        w->show();
        auto m = w->findChild<QFileSystemModel *>();
        QVERIFY(m);
        QTRY_COMPARE(m->rowCount(m->index(dir.path())), 1);
        auto entry = m->index(f.fileName());
        QCOMPARE(m->fileName(entry), QString("نص.md"));
        QVERIFY(m->setData(entry, "document.md"));
        QVERIFY(QFile::exists(dir.filePath("document.md")));
    }
    void tabsAndTransfers() {
        QTemporaryDir src, dst;
        QVERIFY(src.isValid() && dst.isValid());
        auto mime = new QMimeData;
        QList<QUrl> urls;
        for (auto name : {"one.txt", "two.txt"}) {
            QFile file(src.filePath(name));
            QVERIFY(file.open(QIODevice::WriteOnly));
            QCOMPARE(file.write(name), 7);
            urls << QUrl::fromLocalFile(file.fileName());
        }
        mime->setUrls(urls);
        qApp->clipboard()->setMimeData(mime);
        std::unique_ptr<Frame> w(files(dst.path()));
        auto tabs = w->findChild<QTabBar *>();
        QVERIFY(tabs);
        QCOMPARE(tabs->count(), 1);
        w->findChild<QAction *>("file.tab")->trigger();
        QCOMPARE(tabs->count(), 2);
        w->findChild<QAction *>("window.close")->trigger();
        QCOMPARE(tabs->count(), 1);
        w->findChild<QAction *>("edit.move")->trigger();
        QTRY_VERIFY(!w->findChild<QProgressBar *>());
        for (auto url : urls) {
            QVERIFY(!QFile::exists(url.toLocalFile()));
            QVERIFY(QFile::exists(dst.filePath(url.fileName())));
        }
        w->findChild<QAction *>("edit.undo")->trigger();
        for (auto url : urls) {
            QFile file(url.toLocalFile());
            QVERIFY(file.open(QIODevice::ReadOnly));
            QCOMPARE(file.readAll(), url.fileName().toUtf8());
            QVERIFY(!QFile::exists(dst.filePath(url.fileName())));
        }
    }
    void fileGestures() {
        QTemporaryDir root;
        std::unique_ptr<Frame> w(files(root.path()));
        QListView *view = nullptr;
        for (auto list : w->findChildren<QListView *>())
            if (qobject_cast<QFileSystemModel *>(list->model()))
                view = list;
        QVERIFY(view);
        auto old = view->iconSize().width();
        QNativeGestureEvent zoom(Qt::ZoomNativeGesture, QPointingDevice::primaryPointingDevice(), 2, {},
                                 {}, {}, .5, {});
        QCoreApplication::sendEvent(view->viewport(), &zoom);
        QVERIFY(view->iconSize().width() > old);
        QVERIFY(view->gridSize().width() > view->iconSize().width());
    }
    void movedCollection() {
        QTemporaryDir src, dst;
        QVERIFY(src.isValid() && dst.isValid());
        auto from = src.filePath("صور"), to = dst.filePath("صور");
        QVERIFY(QDir().mkpath(from + "/nested"));
        auto tag = [](QString path) {
            return "delver/tags/" + QString::fromLatin1(QUrl::toPercentEncoding(path));
        };
        prefs().setValue(tag(from + "/nested"), "blue");
        prefs().setValue(tag(from + "-other"), "red");
        prefs().setValue("delver/queries/sample", QStringList{from + "/nested", "jpg"});
        auto mime = new QMimeData;
        mime->setUrls({QUrl::fromLocalFile(from)});
        qApp->clipboard()->setMimeData(mime);
        std::unique_ptr<Frame> w(files(dst.path()));
        w->findChild<QAction *>("edit.move")->trigger();
        QTRY_VERIFY(!w->findChild<QProgressBar *>());
        QVERIFY(QFileInfo(to + "/nested").isDir());
        QCOMPARE(prefs().value(tag(to + "/nested")).toString(), "blue");
        QCOMPARE(prefs().value("delver/queries/sample").toStringList(),
                 QStringList({to + "/nested", "jpg"}));
        QCOMPARE(prefs().value(tag(from + "-other")).toString(), "red");
        w->findChild<QAction *>("edit.undo")->trigger();
        QVERIFY(QFileInfo(from + "/nested").isDir());
        QCOMPARE(prefs().value(tag(from + "/nested")).toString(), "blue");
        QCOMPARE(prefs().value("delver/queries/sample").toStringList().first(), from + "/nested");
        QVERIFY(!prefs().contains(tag(to + "/nested")));
    }
    void protectChangedTree() {
        QTemporaryDir src, dst;
        auto from = src.filePath("tree"), to = dst.filePath("tree");
        QVERIFY(QDir().mkpath(from + "/sub"));
        QFile f(from + "/sub/record");
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("abc");
        f.close();
        auto mime = new QMimeData;
        mime->setUrls({QUrl::fromLocalFile(from)});
        qApp->clipboard()->setMimeData(mime);
        std::unique_ptr<Frame> w(files(dst.path()));
        w->findChild<QAction *>("edit.move")->trigger();
        QTRY_VERIFY(!w->findChild<QProgressBar *>());
        QFile changed(to + "/sub/record");
        auto when = QFileInfo(changed).lastModified();
        QTest::qWait(10);
        QVERIFY(changed.open(QIODevice::WriteOnly));
        changed.write("xyz");
        changed.flush();
        QVERIFY(changed.setFileTime(when, QFileDevice::FileModificationTime));
        changed.close();
        QTimer::singleShot(80, w.get(), [] {
            if (auto dialog = qobject_cast<QMessageBox *>(QApplication::activeModalWidget()))
                dialog->reject();
        });
        w->findChild<QAction *>("edit.undo")->trigger();
        QVERIFY(!QFileInfo::exists(from));
        QVERIFY(changed.open(QIODevice::ReadOnly));
        QCOMPARE(changed.readAll(), "xyz");
    }
    void privateNotices() {
        Notifications n;
        QSignalSpy invoked(&n, &Notifications::ActionInvoked);
        auto id = n.Notify("App", 0, "", "Notice", "body", {"open", "Open"}, {}, 0);
        bool locked = true;
        n.inhibited = [&] { return locked; };
        n.activate(id, "open");
        QCOMPARE(invoked.count(), 0);
        locked = false;
        n.activate(id, "unregistered");
        QCOMPARE(invoked.count(), 0);
        n.activate(id, "open");
        QCOMPARE(invoked.count(), 1);
        QVERIFY(n.history.isEmpty());
    }
    void settingsKeyboardAndDevices() {
        std::unique_ptr<Frame> w(utility(Dana::Tool::Settings, "sound"));
        w->show();
        QTest::qWait(50);
        auto search = w->findChild<QLineEdit *>("settingsSearch");
        auto back = w->findChild<QToolButton *>("settingsBack");
        QVERIFY(search && back);
        back->setFocus();
        QTest::keyClick(w.get(), Qt::Key_F, Qt::ControlModifier);
        QTRY_VERIFY_WITH_TIMEOUT(search->hasFocus(), 500);
        QVERIFY(w->findChild<QComboBox *>("audioSource"));
        QVERIFY(w->findChild<QComboBox *>("audioSink"));
        auto preview = w->findChild<QWidget *>("displayArrangement");
        QVERIFY(preview && !preview->accessibleName().isEmpty());
        auto rotate = w->findChild<QComboBox *>("screenTransform");
        QVERIFY(rotate && rotate->findData("90") >= 0 && rotate->findData("normal") >= 0);
        QVERIFY(w->findChild<QListWidget *>("wirelessNetworks"));
    }
    void batteryAndWake() {
        QTemporaryDir dir;
        auto file = [&](QString path, QByteArray bytes) {
            QFile f(dir.filePath(path));
            QVERIFY(QDir().mkpath(QFileInfo(f).absolutePath()));
            QVERIFY(f.open(QFile::WriteOnly));
            QCOMPARE(f.write(bytes), bytes.size());
        };
        QVERIFY(batteryReadings(dir.path()).isEmpty());
        file("mouse/type","Battery");
        file("mouse/scope","Device");
        file("pack/type","Battery\n");
        file("pack/status","Discharging");
        file("pack/energy_now","37500000");
        file("pack/energy_full","50000000");
        file("pack/power_now","12500000");
        auto cells = batteryReadings(dir.path());
        QCOMPARE(cells.size(),1);
        QCOMPARE(cells.first().percent,75);
        QCOMPARE(cells.first().watts,12.5);
        QCOMPARE(cells.first().wattHours,37.5);
        file("pack/present","0");
        file("pack2/type","Battery");
        file("pack2/charge_now","2000000");
        file("pack2/charge_full","5000000");
        file("pack2/voltage_now","11500000");
        file("pack2/current_now","-1000000");
        cells=batteryReadings(dir.path());
        QCOMPARE(cells.size(),1);
        QCOMPARE(cells.first().percent,40);
        QCOMPARE(cells.first().watts,11.5);
        QCOMPARE(cells.first().wattHours,23.0);
        file("pack2/charge_full","0");
        file("pack2/voltage_now","bad");
        file("pack2/capacity","200");
        cells=batteryReadings(dir.path());
        QCOMPARE(cells.first().percent,-1);
        QVERIFY(cells.first().watts<0);
        std::unique_ptr<Frame> window(utility(Dana::Tool::Settings,"power"));
        auto minutes=window->findChild<QSpinBox *>("wakeMinutes");
        QVERIFY(minutes);
        QCOMPARE(minutes->minimum(),1);
        QCOMPARE(minutes->maximum(),1440);
        QVERIFY(window->findChild<QPushButton *>("scheduleWake"));
        QVERIFY(window->findChild<QPushButton *>("cancelWake"));
    }
    void scannedHardware() {
        QTemporaryDir fixtures;
        const auto path = qgetenv("PATH");
        auto restore = qScopeGuard([&] { qputenv("PATH", path); });
        for (auto name : {"pw-dump", "nmcli", "bluetoothctl", "wpctl"}) {
            QFile tool(fixtures.filePath(name));
            QVERIFY(tool.open(QIODevice::WriteOnly));
            tool.write(R"TEST(#!/bin/sh
case "${0##*/}" in
pw-dump) echo '[{"id":8,"type":"PipeWire:Interface:Node","info":{"props":{"media.class":"Audio/Source","node.name":"studio.mic","node.description":"Studio"}}},{"id":9,"type":"PipeWire:Interface:Node","info":{"props":{"media.class":"Audio/Sink","node.name":"my.speaker","node.description":"Speaker"}}},{"id":11,"type":"PipeWire:Interface:Node","info":{"props":{"media.class":"Audio/Source","node.name":"test.monitor"}}}]';;
nmcli) printf '%s\n' '*:00\:AB\:CD\:02\:03\:04:91:WPA2:كود\:A' ':FF\:FF\:FF\:FF\:FF\:FF:73:--:Public' 'garbage';;
bluetoothctl) echo 'Device 00:01:02:AA:BB:CC Audio Headset';;
wpctl) if [ "$1" = set-mute ]; then printf '%s' "$3" > "$0.$2"; fi
  if [ -e "$0.$2" ] && [ "$(cat "$0.$2")" = 1 ]; then echo 'Volume: 0.50 [MUTED]'; else echo 'Volume: 0.50'; fi;;
esac
)TEST");
            tool.close();
            QVERIFY(tool.setPermissions(QFile::ReadOwner | QFile::ExeOwner));
        }
        qputenv("PATH", fixtures.path().toUtf8() + ":" + path);
        std::unique_ptr<Frame> w(utility(Dana::Tool::Settings, "wifi"));
        auto delay = w->findChild<QComboBox *>("idleLockMinutes");
        QVERIFY(delay && delay->count() == 4);
        QCOMPARE(delay->currentData().toInt(), 10);
        delay->setCurrentIndex(0);
        QCOMPARE(prefs().value("idleLockMinutes").toInt(), 1);
        prefs().remove("idleLockMinutes");
        QVERIFY(w->findChild<QPushButton *>("wifiHidden"));
        QVERIFY(w->findChild<QPushButton *>("deviceDrivers"));
        auto networks = w->findChild<QListWidget *>("wirelessNetworks");
        QVERIFY(networks);
        QTRY_COMPARE(networks->count(), 2);
        QCOMPARE(networks->item(0)->data(Qt::UserRole).toString(), "00:AB:CD:02:03:04");
        QVERIFY(networks->item(0)->text().contains("كود:A"));
        networks->setCurrentRow(1);
        auto timer = w->findChild<QTimer *>("wifiPoll");
        QVERIFY(timer && timer->interval() >= 3000);
        w->show();
        auto poll = [&] { QVERIFY(QMetaObject::invokeMethod(timer, "timeout", Qt::DirectConnection)); };
        auto change = [&](QByteArray line) {
            QFile tool(fixtures.filePath("nmcli"));
            QVERIFY(tool.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
            QVERIFY(tool.open(QIODevice::WriteOnly | QIODevice::Truncate));
            tool.write("#!/bin/sh\necho '" + line + "'\n");
        };
        change(R"(:FF\:FF\:FF\:FF\:FF\:FF:61:--:Public)");
        poll();
        QTRY_COMPARE(networks->count(), 1);
        QCOMPARE(networks->currentRow(), 0);
        QVERIFY(w->findChild<QPushButton *>("joinWifi")->isEnabled());
        // NetworkManager can leave an anonymous scan alongside the joined SSID.
        change(R"(:FF\:FF\:FF\:FF\:FF\:FF:100:WPA2:
:ff\:ff\:ff\:ff\:ff\:ff:100:WPA2:Public
*:FF\:FF\:FF\:FF\:FF\:FF:83:WPA2:Public
:FF\:FF\:FF\:FF\:FF\:FF:99:WPA2:Public
:AA\:BB\:CC\:DD\:EE\:FF:60:WPA2:)");
        poll();
        QTRY_VERIFY(!w->findChild<QPushButton *>("joinWifi")->isEnabled());
        QVERIFY(w->findChild<QLabel *>("wifiStatus")->text().contains("Public"));
        QCOMPARE(networks->count(), 2);
        QCOMPARE(networks->item(0)->data(Qt::UserRole + 2).toString(), "Public");
        QVERIFY(networks->item(0)->text().contains("83%"));
        QVERIFY(!(networks->item(0)->flags() & Qt::ItemIsEnabled));
        QCOMPARE(networks->item(1)->data(Qt::UserRole).toString(), "AA:BB:CC:DD:EE:FF");
        std::unique_ptr<Frame> s(utility(Dana::Tool::Settings, "sound"));
        auto inputs = s->findChild<QComboBox *>("audioSource");
        auto outputs = s->findChild<QComboBox *>("audioSink");
        QVERIFY(inputs && outputs);
        QTRY_VERIFY(inputs->findData("studio.mic") >= 0);
        QCOMPARE(inputs->findData("test.monitor"), -1);
        QCOMPARE(inputs->findData("my.speaker"), -1);
        QTRY_VERIFY(outputs->findData("my.speaker") >= 0);
        auto mute = s->findChild<QCheckBox *>("outputMute");
        auto level = s->findChild<QLabel *>("outputPercent");
        QVERIFY(mute && level);
        QTRY_COMPARE(level->text(), "50%");
        QVERIFY(!mute->isChecked() && mute->isEnabled());
        mute->click();
        QTRY_VERIFY(mute->isEnabled());
        QVERIFY(mute->isChecked());
        std::unique_ptr<Frame> cap(utility(Dana::Tool::Capture, {}));
        auto mic = cap->findChild<QCheckBox *>("includeAudio");
        auto choice = cap->findChild<QComboBox *>("recordingSource");
        QVERIFY(mic && choice);
        mic->setChecked(true);
        QTRY_VERIFY(choice->findData("studio.mic") >= 0);
        QCOMPARE(choice->findData("test.monitor"), -1);
    }
    void recordingDeviceConsent() {
        std::unique_ptr<Frame> w(utility(Dana::Tool::Capture, {}));
        auto mic = w->findChild<QCheckBox *>("includeAudio");
        auto sources = w->findChild<QComboBox *>("recordingSource");
        QVERIFY(mic && sources);
        QVERIFY(!mic->isChecked() && !sources->isEnabled());
        mic->setChecked(true);
        QVERIFY(sources->isEnabled());
        mic->setChecked(false);
        QVERIFY(!sources->isEnabled());
    }
    void recursiveCopy() {
        QTemporaryDir src, dst;
        QVERIFY(QDir(src.path()).mkpath("folder/nested"));
        QFile file(src.filePath("folder/nested/.hidden"));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("hello");
        file.close();
        auto data = new QMimeData;
        data->setUrls({QUrl::fromLocalFile(src.filePath("folder"))});
        qApp->clipboard()->setMimeData(data);
        std::unique_ptr<Frame> w(files(dst.path()));
        w->findChild<QAction *>("edit.paste")->trigger();
        QTRY_VERIFY(!w->findChild<QProgressBar *>());
        QFile copied(dst.filePath("folder/nested/.hidden"));
        QVERIFY(copied.open(QIODevice::ReadOnly));
        QCOMPARE(copied.readAll(), "hello");
        QVERIFY(file.exists());
    }
    void archives() {
        if (QStandardPaths::findExecutable("bsdtar").isEmpty())
            QSKIP("Requires libarchive-tools");
        QTemporaryDir dir;
        QFile f(dir.filePath("تقرير.txt"));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("test");
        f.close();
        std::unique_ptr<Frame> w(files(dir.path()));
        auto model = w->findChild<QFileSystemModel *>();
        auto view = model ? w->findChildren<QListView *>() : QList<QListView *>{};
        auto select = [&](QString path) {
            auto item = model->index(path);
            for (auto v : view)
                if (v->model() == model && item.isValid()) {
                    v->setCurrentIndex(item);
                    v->selectionModel()->select(item, QItemSelectionModel::ClearAndSelect);
                    return true;
                }
            return false;
        };
        QTRY_VERIFY(select(f.fileName()));
        w->findChild<QAction *>("file.zip")->trigger();
        QTRY_VERIFY(QFileInfo::exists(f.fileName() + ".zip"));
        QTRY_VERIFY(select(f.fileName() + ".zip"));
        w->findChild<QAction *>("file.extract")->trigger();
        QFile restored(dir.filePath("تقرير.txt 2/تقرير.txt"));
        QTRY_VERIFY(restored.exists());
        QVERIFY(restored.open(QIODevice::ReadOnly));
        QCOMPARE(restored.readAll(), "test");
    }
    void noteSearchAndCase() {
        std::unique_ptr<Frame> w(note({}));
        w->editor->setPlainText("abc abc");
        w->findChild<QLineEdit *>()->setText("abc");
        auto next = w->findChild<QAction *>("edit.next");
        next->trigger();
        QCOMPARE(w->editor->textCursor().selectionStart(), 0);
        next->trigger();
        QCOMPARE(w->editor->textCursor().selectionStart(), 4);
        QVERIFY(w->findChild<QLabel *>("counts")->text().contains("3"));
        w->findChild<QAction *>("edit.upper")->trigger();
        QCOMPARE(w->editor->toPlainText(), "abc ABC");
        w->editor->undo();
        QCOMPARE(w->editor->toPlainText(), "abc abc");
    }
    void welcomeAndTheme() {
        std::unique_ptr<Frame> w(utility(Dana::Tool::Settings, "welcome"));
        auto tabs = w->findChild<QStackedWidget *>();
        auto edge = w->findChild<QComboBox *>("dockEdge");
        auto finish = w->findChild<QPushButton *>("welcomeFinish");
        QVERIFY(edge && finish && tabs && tabs->currentWidget()->isAncestorOf(finish));
        edge->setCurrentIndex(2);
        QCOMPARE(prefs().value("dockEdge").toString(), "right");
        finish->click();
        QVERIFY(QFileInfo::exists(root.filePath("danaos/welcome-done")));
        QFile data(root.filePath("danaos/settings.json"));
        QVERIFY(data.open(QIODevice::ReadOnly));
        auto json = QJsonDocument::fromJson(data.readAll()).object();
        QVERIFY(json.contains("appearance") && json.contains("language"));
        QCOMPARE(json["unrelated"].toInt(), 42);
    }
    void firstStoreVisit() {
        QTemporaryDir bin;
        QFile tool(bin.filePath("flatpak"));
        QVERIFY(tool.open(QIODevice::WriteOnly));
        tool.write("#!/bin/sh\ncase $1 in list|remotes) exit 0 ;; *) echo unexpected > \"$0.changed\"; exit 1 ;; esac\n");
        tool.close();
        QVERIFY(tool.setPermissions(QFileDevice::ReadOwner | QFileDevice::ExeOwner));
        auto path = qgetenv("PATH");
        auto restore = qScopeGuard([&] { qputenv("PATH", path); });
        qputenv("PATH", bin.path().toUtf8());
        std::unique_ptr<Frame> w(utility(Dana::Tool::Software, {}));
        auto apps = w->findChild<QTreeWidget *>("softwareResults");
        QVERIFY(apps);
        QTRY_COMPARE(apps->topLevelItemCount(), 4);
        QVERIFY(w->findChild<QPushButton *>("store.featured")->isChecked());
        QVERIFY(!QFile::exists(tool.fileName() + ".changed"));
    }
    void storeTransaction() {
        QTemporaryDir bin;
        QFile tool(bin.filePath("flatpak"));
        QVERIFY(tool.open(QIODevice::WriteOnly));
        tool.write(R"(#!/bin/sh
case "$1" in
    remotes) echo flathub ;;
    list) if test -f "$0.installed"; then printf 'org.test.Editor\tEditor\t2.1\tflathub\n'; fi ;;
    search) printf 'org.test.Editor\tEditor\t2.1\tflathub\n' ;;
    install) test "$2" = --user || exit 3
             echo 'Downloading 42%'
             /bin/sleep 0.35
             echo installed > "$0.installed" ;;
    uninstall) test "$2" = --user || exit 3
               /bin/rm "$0.installed" ;;
    *) exit 1 ;;
esac
)");
        tool.close();
        QVERIFY(tool.setPermissions(QFileDevice::ReadOwner | QFileDevice::ExeOwner));
        const auto path = qgetenv("PATH");
        auto restore = qScopeGuard([&] { qputenv("PATH", path); });
        qputenv("PATH", bin.path().toUtf8());
        std::unique_ptr<Frame> w(utility(Dana::Tool::Software, {}));
        w->show();
        auto query = w->findChild<QLineEdit *>();
        auto apps = w->findChild<QTreeWidget *>("softwareResults");
        auto launch = w->findChild<QPushButton *>("launchApp");
        auto install = w->findChild<QPushButton *>("store.install");
        auto remove = w->findChild<QPushButton *>("store.uninstall");
        auto progress = w->findChild<QProgressBar *>("storeProgress");
        QVERIFY(query && apps && launch);
        QTRY_VERIFY(query->isEnabled());
        query->setText("Editor");
        emit query->returnPressed();
        QTRY_COMPARE(apps->topLevelItemCount(), 1);
        apps->setCurrentItem(apps->topLevelItem(0));
        QVERIFY(install && remove && progress);
        auto confirm = [] {
            QTimer::singleShot(40, [] {
                if (auto box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget()))
                    box->done(QMessageBox::Yes);
            });
        };
        confirm();
        install->click();
        QTRY_VERIFY(progress->isVisible() && !install->isEnabled());
        QVERIFY(!w->guard());
        QTRY_VERIFY(query->isEnabled() && !progress->isVisible());
        QVERIFY(apps->isVisible() && apps->currentItem() && launch->isEnabled());
        QCOMPARE(apps->currentItem()->text(1), "org.test.Editor");
        confirm();
        remove->click();
        QTRY_VERIFY(query->isEnabled() && apps->topLevelItemCount() == 0);
        QVERIFY(w->guard());
    }
    void softwareSelection() {
        auto order = prefs().value("preferredLanguages");
        auto previous = prefs().value("arabic");
        auto overrides = prefs().value("appLanguages");
        auto restoreLanguage = qScopeGuard([&] {
            if (previous.isValid())
                prefs().setValue("arabic", previous);
            else
                prefs().remove("arabic");
            if (overrides.isValid())
                prefs().setValue("appLanguages", overrides);
            else
                prefs().remove("appLanguages");
            if (order.isValid())
                prefs().setValue("preferredLanguages", order);
        });
        prefs().remove("preferredLanguages");
        prefs().remove("appLanguages");
        prefs().remove("arabic");
        QTemporaryDir bin;
        QFile tool(bin.filePath("flatpak"));
        QVERIFY(tool.open(QIODevice::WriteOnly));
        tool.write(R"(#!/bin/sh
case "$1" in
    remotes) printf 'other\ntest\n' ;;
    list) printf 'org.test.Installed\tInstalled\t1.0\tother\n' ;;
    search) printf 'org.test.Example\tExample\t2.0\ttest\n' ;;
    info) echo 'app/org.test.Example/x86_64/stable' ;;
    run) printf '%s' "$*" > "$0.launch" ;;
    *) exit 1 ;;
esac
)");
        tool.close();
        QVERIFY(tool.setPermissions(QFileDevice::ReadOwner | QFileDevice::ExeOwner));
        auto path = qgetenv("PATH");
        auto restore = qScopeGuard([&] { qputenv("PATH", path); });
        qputenv("PATH", bin.path().toUtf8());
        std::unique_ptr<Frame> w(utility(Dana::Tool::Software, {}));
        auto source = w->findChild<QComboBox *>();
        auto query = w->findChild<QLineEdit *>();
        auto apps = w->findChild<QTreeWidget *>("softwareResults");
        auto launch = w->findChild<QPushButton *>("launchApp");
        QVERIFY(source && query && apps && launch);
        QTRY_COMPARE(source->count(), 2);
        QTRY_VERIFY(query->isEnabled());
        QCOMPARE(apps->topLevelItemCount(), 1);
        QCOMPARE(apps->topLevelItem(0)->text(1), "org.test.Installed");
        query->setText("example");
        emit query->returnPressed();
        QTRY_VERIFY(query->isEnabled());
        QCOMPARE(apps->topLevelItemCount(), 1);
        apps->setCurrentItem(apps->topLevelItem(0));
        QCOMPARE(query->text(), "org.test.Example");
        QCOMPARE(source->currentText(), "test");
        query->setText("--command=foo");
        launch->click();
        QFile capture(bin.filePath("flatpak.launch"));
        QVERIFY(!capture.exists());
        query->setText("org.test.Example");
        launch->click();
        QTRY_VERIFY(capture.size() > 0);
        QVERIFY(capture.open(QIODevice::ReadOnly));
        QCOMPARE(capture.readAll(), "run --user org.test.Example");
        capture.close();
        QVERIFY(capture.remove());
        // Older installations only wrote the Arabic toggle.
        prefs().setValue("arabic", true);
        launch->click();
        QTRY_VERIFY(capture.size() > 0);
        QVERIFY(capture.open(QIODevice::ReadOnly));
        QCOMPARE(capture.readAll(), "run --user --env=LANGUAGE=ar:en --unset-env=LC_ALL --env=LANG=ar_SA.UTF-8 --env=LC_MESSAGES=ar_SA.UTF-8 org.test.Example");
        capture.close();
        QVERIFY(capture.remove());
        prefs().remove("arabic");
        prefs().setValue("preferredLanguages", QStringList{"en", "ar"});
        prefs().setValue("appLanguages", QStringList{"org.test.Example=ar"});
        launch->click();
        QTRY_VERIFY(capture.size() > 0);
        QVERIFY(capture.open(QIODevice::ReadOnly));
        QCOMPARE(capture.readAll(),
                 "run --user --env=LANGUAGE=ar:en --unset-env=LC_ALL --env=LANG=ar_SA.UTF-8 "
                 "--env=LC_MESSAGES=ar_SA.UTF-8 org.test.Example");
        prefs().remove("preferredLanguages");
    }
    void removableChecks_data() {
        QTest::addColumn<QString>("fs");
        QTest::addColumn<bool>("checkable");
        for (const auto &fs :
             {"ext2", "ext3", "ext4", "vfat", "exfat", "ntfs", "xfs", "btrfs", "f2fs", "udf", "nilfs2"})
            QTest::newRow(fs) << QString(fs) << true;
        for (const auto &fs : {"swap", "unknown"})
            QTest::newRow(fs) << QString(fs) << false;
    }
    void removableChecks() {
        QFETCH(QString, fs);
        QFETCH(bool, checkable);
        QTemporaryDir bin;
        QFile fixture(bin.filePath("lsblk"));
        QVERIFY(fixture.open(QIODevice::WriteOnly));
        fixture.write(QString(R"(#!/bin/sh
echo '{"blockdevices":[{"name":"/dev/test1","type":"part","fstype":"%1","uuid":"volume","rm":true},{"name":"/dev/test2","type":"part","fstype":"%1","uuid":"readonly","rm":true,"ro":true}]}'
)")
                          .arg(fs)
                          .toUtf8());
        fixture.close();
        QVERIFY(fixture.setPermissions(QFileDevice::ReadOwner | QFileDevice::ExeOwner));
        auto path = qgetenv("PATH");
        qputenv("PATH", bin.path().toUtf8());
        std::unique_ptr<Frame> w(disks());
        qputenv("PATH", path);
        auto tree = w->findChild<QTreeWidget *>("volumes");
        QTRY_COMPARE(tree->topLevelItemCount(), 2);
        QVERIFY(w->findChild<QPushButton *>("partitionEditor"));
        auto check = w->findChild<QPushButton *>("checkVolume");
        auto repair = w->findChild<QPushButton *>("repairVolume");
        tree->setCurrentItem(tree->topLevelItem(0));
        QCOMPARE(check->isEnabled(), checkable);
        QVERIFY(!repair->isEnabled());
        tree->setCurrentItem(tree->topLevelItem(1));
        QVERIFY(!check->isEnabled() && !repair->isEnabled());
    }
    void disksFixture() {
        QTemporaryDir bin;
        QFile fixture(bin.filePath("lsblk"));
        QVERIFY(fixture.open(QIODevice::WriteOnly));
        fixture.write(R"(#!/bin/sh
echo '{"blockdevices":[{"name":"/dev/test","type":"disk","children":[{"name":"/dev/test1","type":"part","fstype":"ext4","size":4096,"mountpoint":"/"},{"name":"/dev/test2","type":"part","fstype":"ext4","uuid":"mock","rm":true,"size":4096},{"name":"/dev/test3","type":"part","fstype":"ext4","uuid":"mock2","size":4096}]}]}'
)");
        fixture.close();
        QVERIFY(fixture.setPermissions(QFileDevice::ReadOwner | QFileDevice::ExeOwner));
        auto path = qgetenv("PATH");
        qputenv("PATH", bin.path().toUtf8());
        std::unique_ptr<Frame> w(disks());
        qputenv("PATH", path);
        auto tree = w->findChild<QTreeWidget *>("volumes");
        QVERIFY(tree);
        QTRY_COMPARE(tree->topLevelItemCount(), 1);
        auto volume = tree->topLevelItem(0)->child(0);
        QVERIFY(volume);
        QCOMPARE(volume->text(0), "/dev/test1");
        QVERIFY(!volume->data(0, Qt::UserRole).toBool());
        QVERIFY(w->findChild<QPushButton *>("partitionEditor"));
        auto check = w->findChild<QPushButton *>("checkVolume");
        auto repair = w->findChild<QPushButton *>("repairVolume");
        QVERIFY(check && repair);
        tree->setCurrentItem(volume);
        QVERIFY(!check->isEnabled() && !repair->isEnabled());
        tree->setCurrentItem(volume->parent()->child(1));
        QVERIFY(check->isEnabled() && !repair->isEnabled());
        tree->setCurrentItem(volume->parent()->child(2));
        QVERIFY(!check->isEnabled() && !repair->isEnabled());
        auto refresh = w->findChild<QPushButton *>("refreshVolumes");
        QVERIFY(refresh);
        qputenv("PATH", bin.path().toUtf8());
        refresh->click();
        qputenv("PATH", path);
        QTRY_VERIFY(refresh->isEnabled());
        QVERIFY(tree->currentItem());
        QCOMPARE(tree->currentItem()->text(0), "/dev/test3");
    }
    void pdfNavigation() {
        if (QStandardPaths::findExecutable("pdfinfo").isEmpty() ||
            QStandardPaths::findExecutable("pdftoppm").isEmpty())
            QSKIP("Requires poppler-utils");
        auto file = root.filePath("pages.pdf");
        {
            QPdfWriter pdf(file);
            QPainter painter(&pdf);
            painter.drawText(500, 500, "1");
            QVERIFY(pdf.newPage());
            painter.drawText(500, 500, "2");
        }
        std::unique_ptr<Frame> w(utility(Dana::Tool::Preview, file));
        auto pages = w->findChild<QSpinBox *>("pdfPage");
        QVERIFY(pages);
        QTRY_COMPARE(pages->maximum(), 2);
        w->findChild<QAction *>("view.next")->trigger();
        QCOMPARE(pages->value(), 2);
        auto output = w->body->itemAt(0)->widget();
        auto image = qobject_cast<QLabel *>(output);
        QVERIFY(image);
        QTRY_VERIFY(!image->pixmap().isNull());
        w->findChild<QAction *>("view.previous")->trigger();
        QCOMPARE(pages->value(), 1);
    }
    void appearance() {
        auto cfg = prefs();
        cfg.setValue("arabic", true);
        cfg.setValue("dark", true);
        cfg.sync();
        applyTheme();
        QVERIFY(rtl());
        QVERIFY(surface().lightness() < 100);
        cfg.setValue("arabic", false);
        cfg.setValue("dark", false);
        cfg.sync();
        applyTheme();
        QVERIFY(!rtl());
        QVERIFY(surface().lightness() > 200);
    }
    void alerts() {
        Notifications n;
        QSignalSpy signal(&n, &Notifications::ActionInvoked);
        auto id = n.Notify("Sample", 0, "", "A", "test", {"open", "Open"}, {}, 10000);
        QCOMPARE(n.Notify("Sample", id, "", "B", "test", {"open", "Open"}, {}, 10000), id);
        QCOMPARE(n.history.size(), 1);
        QCOMPARE(n.history.first().title, "B");
        n.activate(id, "open");
        QCOMPARE(signal.count(), 1);
        n.clear();
        QVERIFY(n.history.isEmpty());
    }
    void lifetime() {
        for (int i = 0; i < 100; i++) {
            std::unique_ptr<Frame> n(note({}));
            n->show();
            n->close();
        }
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QVERIFY(!current());
    }
};
QTEST_MAIN(NativeTests)
#include "native.moc"
