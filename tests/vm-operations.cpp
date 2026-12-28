// Exercise actual DanaKit controls in a disposable graphical test account.
// Deliberately not installed. Refuse other machines, accounts and storage.
#include "native.hpp"
#include <QtTest>
#include <memory>
#include <cstdio>

static bool guest() {
    QFile product("/sys/class/dmi/id/product_name");
    if (!product.open(QIODevice::ReadOnly))
        return false;
    auto model = product.readAll().trimmed();
    return qEnvironmentVariable("DANA_TEST_GUEST") == "yes" &&
           QSysInfo::machineHostName() == "dana-lab" && QDir::homePath() == "/home/lab" &&
           (model.startsWith("Standard PC") || model == "DanaOS-QEMU-Dual" ||
            model == "DanaOS-QEMU-Triple");
}
static void logText(const QString &s) {
    fprintf(stdout, "%s\n", qPrintable(s));
    fflush(stdout);
}
static bool udf = false;
static bool usb() {
    if (udf) {
        QProcess p;
        p.start("lsblk", {"-dn", "-o", "TRAN,SERIAL,RM", "/dev/sdb"});
        return p.waitForFinished(3000) && p.readAllStandardOutput().simplified() == "usb DANA-QA-UDF 1";
    }
    QProcess p;
    p.start("lsblk", {"-dn", "-o", "TRAN,SERIAL,RM", "/dev/sda"});
    return p.waitForFinished(3000) && p.readAllStandardOutput().simplified() == "usb DANA-QA-USB 1";
}
// Exercise actual rclone over an alias to an isolated temporary directory.
// The test does not invoke OAuth, web links or any external account.
static int servicesTrial() {
    QTemporaryDir root;
    if (!root.isValid())
        return 70;
    qputenv("XDG_CONFIG_HOME", root.path().toUtf8());
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, root.path());
    QDir dir(root.path());
    if (!dir.mkpath("danaos/cloud") || !dir.mkpath("remote/DanaOS"))
        return 71;
    QFile cfg(dir.filePath("danaos/cloud/drive.conf"));
    if (!cfg.open(QIODevice::WriteOnly | QIODevice::NewOnly))
        return 72;
    cfg.write("[dana]\ntype = alias\nremote = " + dir.filePath("remote").toUtf8() + "\n");
    cfg.close();
    auto source = dir.filePath("sample.txt"), target = dir.filePath("result.txt");
    QFile payload(source);
    if (!payload.open(QIODevice::WriteOnly | QIODevice::NewOnly))
        return 73;
    auto text = QString("DanaOS • تجربة نقل الملفات").toUtf8();
    payload.write(text);
    payload.close();
    std::unique_ptr<DK::Frame> w(DK::utility(Dana::Tool::Settings, "services"));
    w->show();
    QTest::qWait(300);
    auto files = w->findChild<QComboBox *>("remoteFiles");
    auto send = w->findChild<QPushButton *>("backupToDrive");
    auto get = w->findChild<QPushButton *>("downloadDrive");
    if (!files || !send || !get || !send->isEnabled() || get->isEnabled())
        return 74;
    QTimer handle;
    int step = 0;
    QObject::connect(&handle, &QTimer::timeout, w.get(), [&] {
        auto modal = QApplication::activeModalWidget();
        if (auto dialog = qobject_cast<QFileDialog *>(modal)) {
            if (step == 0 || step == 2 || step == 3) {
                dialog->selectFile(step == 0 ? source : target);
                if (auto field = dialog->findChild<QLineEdit *>("fileNameEdit"))
                    field->setText(step == 0 ? source : target);
                ++step;
                QMetaObject::invokeMethod(dialog, "accept", Qt::QueuedConnection);
            }
        } else if (auto ask = qobject_cast<QMessageBox *>(modal)) {
            if (step == 1 && ask->text().contains(source) && ask->button(QMessageBox::Yes)) {
                step++;
                ask->button(QMessageBox::Yes)->click();
            } else if (step == 4 && ask->button(QMessageBox::Yes)) {
                step++;
                ask->button(QMessageBox::Yes)->click();
            } else
                ask->reject();
        }
    });
    handle.start(120);
    send->click();
    if (!QTest::qWaitFor([&] { return files->count() == 1 && get->isEnabled(); }, 10000))
        return 75;
    logText("PASS rclone local alias upload and list");
    get->click();
    if (!QTest::qWaitFor([&] { return QFileInfo::exists(target) && get->isEnabled(); }, 10000))
        return 76;
    QFile result(target);
    if (!result.open(QIODevice::ReadOnly) || result.readAll() != text)
        return 77;
    result.close();
    logText("PASS rclone local alias download verified");
    if (!result.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return 78;
    result.write("keep");
    result.close();
    get->click();
    if (!result.open(QIODevice::ReadOnly) || result.readAll() != "keep")
        return 79;
    logText("PASS refused overwrite");
    handle.stop();
    auto stack = w->findChild<QStackedWidget *>("settingsPages");
    auto side = w->findChild<QListWidget *>("settingsSidebar");
    QSet<QString> visited;
    for (int i = 0; i < side->count(); i++) {
        auto item = side->item(i);
        if (item->isHidden())
            continue;
        side->setCurrentRow(i);
        QTest::qWait(100);
        if (stack->currentWidget()->objectName() != item->data(Qt::UserRole).toString())
            return 80;
        visited << stack->currentWidget()->objectName();
    }
    for (auto b : w->findChildren<QPushButton *>())
        if (b->objectName().startsWith("route.")) {
            b->click();
            QTest::qWait(100);
            if (stack->currentWidget()->objectName() != b->objectName().mid(6))
                return 81;
            visited << stack->currentWidget()->objectName();
        }
    logText(QString("PASS visited %1/%2 settings pages").arg(visited.size()).arg(stack->count()));
    auto start = w->findChild<QCheckBox *>("start.notes");
    start->click();
    if (!QFileInfo::exists(dir.filePath("danaos/login/dana-option-notes.desktop")))
        return 82;
    start->click();
    if (QFileInfo::exists(dir.filePath("danaos/login/dana-option-notes.desktop")))
        return 83;
    logText("PASS add/remove login item");
    return visited.size() == stack->count() ? 0 : 84;
}
static int desktopTrial() {
    if (!usb())
        return 30;
    auto show = [](Dana::Tool tool, QString page) {
        auto window = std::unique_ptr<DK::Frame>(DK::utility(tool, page));
        window->show();
        QTest::qWait(300);
        return window;
    };
    auto devices = show(Dana::Tool::Settings, "network");
    auto profile = devices->findChild<QComboBox *>("networkProfiles");
    auto reload = devices->findChild<QToolButton *>("networkProfilesRefresh");
    if (!profile || !reload)
        return 31;
    reload->click();
    if (!QTest::qWaitFor([&] { return profile->count() > 0; }, 5000))
        return 32;
    logText("PASS saved NetworkManager profiles");
    devices->findChild<QLineEdit *>("settingsSearch")->setText("Bluetooth");
    if (devices->findChild<QListWidget *>()->currentItem()->data(Qt::UserRole).toString() !=
        "bluetooth")
        return 33;
    if (devices->findChild<QComboBox *>("accountList")->findData("lab") < 0)
        return 34;
    logText("PASS search and account selection");
    devices.reset();
    auto screens = show(Dana::Tool::Settings, "displays");
    auto outputs = screens->findChild<QComboBox *>("displayList");
    if (!QTest::qWaitFor([&] { return outputs && outputs->count() == 3; }, 6000))
        return 35;
    outputs->setCurrentText("Virtual-3");
    auto x = screens->findChild<QSpinBox *>("screenX"), y = screens->findChild<QSpinBox *>("screenY");
    if (!x || !y || outputs->currentText() != "Virtual-3")
        return 36;
    auto pos = [] {
        QProcess p;
        p.start("wlr-randr", {"--json"});
        if (p.waitForFinished(3000))
            for (auto v : QJsonDocument::fromJson(p.readAllStandardOutput()).array())
                if (v.toObject()["name"] == "Virtual-3")
                    return v.toObject()["position"].toObject()["y"].toInt();
        return -999;
    };
    int old = pos();
    if (old != y->value())
        return 37;
    y->setValue(old + 20);
    screens->findChild<QPushButton *>("tryDisplay")->click();
    if (!QTest::qWaitFor([&] {
            auto box = screens->findChild<QMessageBox *>();
            return box && box->isVisible();
        }, 6500) || pos() != old + 20)
        return 38;
    screens->findChild<QMessageBox *>()->reject();
    if (!QTest::qWaitFor([&] { return pos() == old; }, 6000))
        return 38;
    logText("PASS Virtual-3 repositioned and reverted");
    screens.reset();
    auto store = show(Dana::Tool::Software, {});
    auto updates = store->findChild<QPushButton *>("appUpdates");
    if (!QTest::qWaitFor([&] { return updates && updates->isEnabled(); }, 6000))
        return 39;
    updates->click();
    if (!QTest::qWaitFor([&] { return updates->isEnabled(); }, 10000))
        return 40;
    bool ok = false;
    for (auto l : store->findChildren<QLabel *>())
        ok |= l->text() == "Done";
    if (!ok)
        return 41;
    logText("PASS Flatpak user update query");
    store.reset();
    auto n = std::unique_ptr<DK::Frame>(DK::note({}));
    n->show();
    n->editor->setPlainText("ملف ملف");
    n->findChild<QAction *>("edit.replace")->trigger();
    n->findChild<QLineEdit *>("findText")->setText("ملف");
    n->findChild<QLineEdit *>("replaceText")->setText("صورة");
    n->findChild<QAction *>("edit.replaceAll")->trigger();
    if (n->editor->toPlainText() != "صورة صورة")
        return 42;
    n->editor->undo();
    if (n->editor->toPlainText() != "ملف ملف")
        return 43;
    logText("PASS Arabic replace and undo");
    n.reset();
    QTemporaryDir temporary;
    QImage image(90, 40, QImage::Format_ARGB32);
    image.fill(Qt::blue);
    auto png = temporary.filePath("sample.png");
    if (!image.save(png))
        return 44;
    auto preview = show(Dana::Tool::Preview, png);
    preview->findChild<QAction *>("view.rotate")->trigger();
    if (preview->findChild<QLabel *>("imageCanvas")->pixmap().size() != QSize(40, 90))
        return 45;
    preview.reset();
    auto capture = show(Dana::Tool::Capture, {});
    if (!capture->findChild<QPushButton *>("captureDestination"))
        return 46;
    capture.reset();
    logText("PASS image rotation and capture controls");
    QString root = "/media/lab/DANAQA";
    if (QStorageInfo(root).device() != "/dev/sda1" || QStorageInfo(root).rootPath() != root)
        return 47;
    auto files = std::unique_ptr<DK::Frame>(DK::files(root));
    files->show();
    auto sampleName = QString("care-") + QUuid::createUuid().toString(QUuid::Id128) + ".txt";
    QFile f(root + "/" + sampleName);
    if (!f.open(QIODevice::WriteOnly | QIODevice::NewOnly) || f.write("roundtrip") != 9)
        return 48;
    f.close();
    auto model = files->findChild<QFileSystemModel *>();
    auto select = [&](QString path) {
        auto idx = model->index(path);
        for (auto view : files->findChildren<QListView *>()) {
            if (view->model() != model || !idx.isValid() || view->rootIndex() != idx.parent())
                continue;
            view->setCurrentIndex(idx);
            view->selectionModel()->select(idx, QItemSelectionModel::ClearAndSelect);
            return true;
        }
        return false;
    };
    if (!QTest::qWaitFor([&] { return select(f.fileName()); }, 5000))
        return 49;
    files->findChild<QAction *>("file.trash")->trigger();
    if (f.exists())
        return 50;
    logText("PASS removable move to trash");
    files->findChild<QAction *>("go.volumeTrash")->trigger();
    if (!QTest::qWaitFor([&] { return select(model->rootPath() + "/" + sampleName); }, 5000))
        return 51;
    files->findChild<QAction *>("file.restore")->trigger();
    if (!f.open(QIODevice::ReadOnly) || f.readAll() != "roundtrip")
        return 52;
    logText("PASS removable restore");
    return 0;
}
static int cloudTrial(const QString &action) {
    using namespace DK;
    auto wallet = action == "apple" || action == "google";
    const QString base = QDir::homePath() + "/.config/danaos/cloud/";
    std::unique_ptr<Frame> w(utility(Dana::Tool::Settings, wallet ? "wallet" : "sync"));
    w->show();
    QTest::qWait(700);
    if (wallet) {
        const auto host = action == "apple" ? "applepaydemo.apple.com" : "developers.google.com";
        auto link = w->findChild<QPushButton *>("demo." + QString(host));
        if (!link || link->property("target").toUrl().host() != QString(host))
            return 88;
        link->click();
        QTest::qWait(1800);
        logText("OPEN_DEMO " + QString(host));
        return 0;
    }
    // Never touch accounts outside the test fixture.
    if (!QFileInfo::exists("/tmp/dana-cloud-fixture") || !QFileInfo::exists(base + "pair.conf"))
        return 89;
    auto automatic = w->findChild<QCheckBox *>("cloudAutomatic");
    auto once = w->findChild<QPushButton *>("cloudOnce");
    if (!automatic || !once || !automatic->isEnabled())
        return 90;
    if (action == "pause" || action == "enable") {
        if (automatic->isChecked() == (action == "enable"))
            return 91;
        if (action == "enable") {
            QTimer::singleShot(140, w.get(), [] {
                if (auto ask = qobject_cast<QMessageBox *>(QApplication::activeModalWidget()))
                    if (auto yes = ask->button(QMessageBox::Yes))
                        yes->click();
            });
        }
        automatic->click();
        if (!QTest::qWaitFor(
                [&] {
                    return automatic->isEnabled() &&
                           QFileInfo::exists(base + "enabled") == (action == "enable");
                },
                8000))
            return 92;
    } else if (action == "once") {
        if (!once->isEnabled())
            return 93;
        once->click();
        QTest::qWait(1300);
    } else
        return 94;
    logText("CLOUD_GUI_OK " + action);
    return 0;
}
static int routingTrial() {
    std::unique_ptr<DK::Frame> w(DK::utility(Dana::Tool::Settings, "sound"));
    auto sinks = w->findChild<QComboBox *>("audioSink");
    auto sources = w->findChild<QComboBox *>("audioSource");
    w->show();
    if (!sinks || !sources || !QTest::qWaitFor(
            [&] { return sinks->count() >= 3 && sources->count() >= 2; }, 5000))
        return 81;
    auto current = [] {
        QProcess p;
        p.start("wpctl", {"inspect", "@DEFAULT_AUDIO_SINK@"});
        if (!p.waitForFinished(2500))
            return QString();
        static const QRegularExpression re(R"re(node\.name = "([^"]+)")re");
        return re.match(QString::fromUtf8(p.readAllStandardOutput())).captured(1);
    };
    int initial = sinks->findData(current());
    if (initial <= 0)
        return 82;
    QPushButton *use = nullptr;
    for (auto row : w->findChildren<QHBoxLayout *>())
        if (row->indexOf(sinks) >= 0 && row->count() == 3)
            use = qobject_cast<QPushButton *>(row->itemAt(2)->widget());
    if (!use || use->isEnabled())
        return 83;
    for (int index : {initial == 1 ? 2 : 1, initial}) {
        sinks->setCurrentIndex(index);
        if (!use->isEnabled())
            return 84;
        use->click();
        if (!QTest::qWaitFor([&] { return current() == sinks->currentData().toString(); }, 5000))
            return 85;
        QTest::qWait(200);
    }
    logText("PASS selected a different PipeWire output in Settings and restored original route");
    return 0;
}
static int audioTrial() {
    std::unique_ptr<DK::Frame> capture(DK::utility(Dana::Tool::Capture, {}));
    auto mic = capture->findChild<QCheckBox *>("includeAudio");
    auto sources = capture->findChild<QComboBox *>("recordingSource");
    if (!mic || mic->isChecked() || !sources)
        return 73;
    capture->show();
    mic->click();
    if (!QTest::qWaitFor([=] { return sources->findData("dana_lab_mic") >= 0; }, 4000))
        return 74;
    sources->setCurrentIndex(sources->findData("dana_lab_mic"));
    capture->findChild<QSpinBox *>()->setValue(0);
    QDir dest("/tmp/plus-media");
    if (!dest.exists() || !dest.entryList({"*.webm"}).isEmpty())
        return 75;
    capture->findChild<QPushButton *>("captureDestination")->setProperty("folder", dest.path());
    capture->findChild<QPushButton *>("video")->click();
    auto stop = capture->findChild<QPushButton *>("stopRecording");
    if (!QTest::qWaitFor([&] { return stop->isVisible(); }, 5000))
        return 76;
    QTest::qWait(3300);
    stop->click();
    if (!QTest::qWaitFor([&] { return !stop->isVisible(); }, 10000))
        return 77;
    auto entries = dest.entryList({"*.webm"});
    if (entries.size() != 1)
        return 78;
    QFile f(dest.filePath(entries.first()));
    if (!f.open(QIODevice::ReadOnly))
        return 79;
    auto data = f.read(32768);
    if (!data.contains("OpusHead") || !data.contains("V_VP9") || f.size() < 4096)
        return 80;
    logText("PASS DanaCapture WebM with selected virtual PipeWire input, VP9 and Opus");
    return 0;
}
static int displayTrial() {
    std::unique_ptr<DK::Frame> w(DK::utility(Dana::Tool::Settings, "displays"));
    w->show();
    auto outputs = w->findChild<QComboBox *>("displayList");
    auto transform = w->findChild<QComboBox *>("screenTransform");
    auto apply = w->findChild<QPushButton *>("tryDisplay");
    if (!transform || !apply || !outputs ||
        !QTest::qWaitFor([=] { return outputs->count() >= 2; }, 5000))
        return 71;
    outputs->setCurrentIndex(outputs->count() - 1);
    auto name = outputs->currentText();
    auto read = [&] {
        QProcess p;
        p.start("wlr-randr", {"--json"});
        if (!p.waitForFinished(3500))
            return QString();
        for (auto item : QJsonDocument::fromJson(p.readAllStandardOutput()).array())
            if (item.toObject()["name"].toString() == name)
                return item.toObject()["transform"].toString();
        return QString();
    };
    if (read() != "normal" || !apply->isEnabled())
        return 72;
    transform->setCurrentIndex(transform->findData("180"));
    apply->click();
    if (!QTest::qWaitFor(
            [&] { return w->findChild<QMessageBox *>() && w->findChild<QMessageBox *>()->isVisible(); },
            6500))
        return 73;
    if (read() != "180")
        return 74;
    w->findChild<QMessageBox *>()->reject();
    if (!QTest::qWaitFor([&] { return read() == "normal"; }, 6000))
        return 75;
    logText("PASS rotated an active output and restored through the confirmation dialog");
    return 0;
}
static int filesTrial() {
    std::unique_ptr<DK::Frame> w;
    QTimer warnings;
    bool warned = false;
    QObject::connect(&warnings, &QTimer::timeout, [&] {
        if (auto alert = qobject_cast<QMessageBox *>(QApplication::activeModalWidget())) {
            warned = true;
            logText("Delver warning: " + alert->text());
            alert->reject();
        }
    });
    warnings.start(80);
    auto paste = [&](QString from, QString to, bool move) {
        warned = false;
        w.reset(DK::files(to));
        w->show();
        if (!QTest::qWaitForWindowExposed(w.get(), 5000))
            return false;
        auto data = new QMimeData;
        data->setUrls({QUrl::fromLocalFile(from)});
        qApp->clipboard()->setMimeData(data);
        auto current = qApp->clipboard()->mimeData();
        if (!current || current->urls() != QList<QUrl>{QUrl::fromLocalFile(from)}) {
            logText("Clipboard selection unavailable");
            return false;
        }
        w->findChild<QAction *>(move ? "edit.move" : "edit.paste")->trigger();
        return QTest::qWaitFor([&] { return !w->findChild<QProgressBar *>(); }, 12000);
    };
    QTemporaryDir src(QDir::home().filePath("delver-XXXXXX")), dst("/dev/shm/delver-XXXXXX");
    if (!src.isValid() || !dst.isValid() ||
        QStorageInfo(src.path()).device() == QStorageInfo(dst.path()).device())
        return 61;
    QFile f(src.filePath("sample"));
    if (!f.open(QIODevice::WriteOnly) || f.write(QByteArray(2 * 1024 * 1024, 'k')) != 2097152)
        return 62;
    f.close();
    if (!paste(f.fileName(), dst.path(), true) || warned || f.exists() ||
        QFileInfo(dst.filePath("sample")).size() != 2097152)
        return 63;
    w->findChild<QAction *>("edit.undo")->trigger();
    if (warned || !f.exists() || QFileInfo::exists(dst.filePath("sample")))
        return 64;
    logText("PASS cross-volume move and undo");
    QDir small("/tmp/plus-nested/tiny");
    if (!small.exists() || QStorageInfo(small.path()).bytesTotal() > 1048576)
        return 65;
    if (!paste(f.fileName(), small.path(), false) || !warned || !f.exists() ||
        !small.entryList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden).isEmpty())
        return 66;
    logText("PASS full filesystem left source intact and no partial or staging files");
    if (!paste("/tmp/plus-nested", dst.path(), false) || !warned ||
        QFileInfo::exists(dst.filePath("plus-nested")))
        return 67;
    logText("PASS nested mount refused");
    return 0;
}
int main(int argc, char **argv) {
    QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
    QApplication app(argc, argv);
    const auto args = app.arguments();
    if (!guest() || app.platformName() != "wayland" || args.size() != 3)
        return 2;
    if (args.at(1) == "plus") {
        DK::installThemeWatch();
        if (args.at(2) == "files")
            return filesTrial();
        if (args.at(2) == "display")
            return displayTrial();
        if (args.at(2) == "routing")
            return routingTrial();
        if (args.at(2) == "audio")
            return audioTrial();
        return 2;
    }
    if (args.at(1) == "cloud") {
        DK::installThemeWatch();
        return cloudTrial(args.at(2));
    }
    udf = args.at(1) == "udf";
    if (args.at(1) == "services" && args.at(2) == "Trial") {
        DK::installThemeWatch();
        return servicesTrial();
    }
    if (args.at(1) == "desktop" && args.at(2) == "Trial") {
        DK::installThemeWatch();
        return desktopTrial();
    }
    const bool disks = udf || args.at(1) == "usb";
    auto action = args.at(2);
    if (disks && (!usb() || !QStringList{"Mount", "Unmount", "Check", "Repair…"}.contains(action)))
        return 3;
    if (!disks && (!QStringList{"org.gnome.Calculator", "org.danaos.TestApp"}.contains(args.at(1)) ||
                   !QStringList{"Search", "Install", "Uninstall", "Installed", "Permissions",
                                "Update all", "Sources", "Launch"}
                        .contains(action)))
        return 4;
    DK::installThemeWatch();
    std::unique_ptr<DK::Frame> w(DK::utility(disks ? Dana::Tool::Disks : Dana::Tool::Software, {}));
    w->show();
    auto button = [&](QString text) -> QPushButton * {
        for (auto b : w->findChildren<QPushButton *>())
            if (b->text() == text)
                return b;
        return nullptr;
    };
    auto report = [&] {
        for (auto l : w->findChildren<QLabel *>())
            if (!l->text().isEmpty())
                logText(l->text());
        if (auto list = w->findChild<QTreeWidget *>("softwareResults"))
            for (int n = 0; n < qMin(8, list->topLevelItemCount()); ++n)
                logText(list->topLevelItem(n)->text(1));
        if (auto output = w->findChild<QPlainTextEdit *>())
            logText(output->toPlainText().left(1500));
    };
    auto idle = [&] {
        for (auto p : w->findChildren<QProcess *>())
            if (p->state() != QProcess::NotRunning)
                return false;
        return true;
    };
    if (!QTest::qWaitFor(idle, 10000))
        return 5;
    if (disks) {
        auto tree = w->findChild<QTreeWidget *>("volumes");
        auto items =
            tree->findItems((udf ? "/dev/sdb1" : "/dev/sda1"), Qt::MatchExactly | Qt::MatchRecursive);
        if (items.size() != 1 || items[0]->text(1) != (udf ? "DANAUDF" : "DANAQA"))
            return 6;
        tree->setCurrentItem(items[0]);
        if (action == "Repair…") {
            auto b = button("Check");
            if (!b || !b->isEnabled())
                return 7;
            b->click();
            if (!QTest::qWaitFor([&] { return tree->isEnabled(); }, 180000))
                return 8;
            report();
        }
    } else {
        w->findChild<QLineEdit *>()->setText(args.at(1));
        auto remote = w->findChild<QComboBox *>();
        const auto origin = args.at(1) == "org.gnome.Calculator" ? "flathub" : "danatest";
        remote->setCurrentText(origin);
        if (action == "Install" && remote->currentText() != origin)
            return 9;
    }
    auto b = button(action);
    if (!b || !b->isEnabled()) {
        report();
        return 10;
    }
    bool accepted = false;
    QTimer confirms;
    QObject::connect(&confirms, &QTimer::timeout, w.get(), [&] {
        auto dialog = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
        if (!dialog)
            return;
        const auto prompt = dialog->text();
        bool expected = disks ? (prompt.contains((udf ? "/dev/sdb1" : "/dev/sda1")) && usb())
                              : (dialog->windowTitle() == "Flatpak" &&
                                 (prompt.contains(args.at(1)) ||
                                  (action == "Update all" && prompt.startsWith("update --user"))));
        if (!expected || accepted || !dialog->button(QMessageBox::Yes)) {
            dialog->reject();
            return;
        }
        accepted = true;
        dialog->button(QMessageBox::Yes)->click();
    });
    confirms.start(80);
    logText("Request " + action);
    b->click();
    if (!QTest::qWaitFor(
            [&] { return idle() && (disks ? button("Refresh")->isEnabled() : b->isEnabled()); },
            900000))
        return 11;
    QTest::qWait(180);
    report();
    if (QStringList{"Mount", "Unmount", "Repair…", "Install", "Uninstall", "Update all"}.contains(
            action) &&
        !accepted)
        return 12;
    if (!disks) {
        for (auto l : w->findChildren<QLabel *>())
            if (l->text() == "Done" || (action == "Launch" && l->text() == "Launch requested"))
                return 0;
        return 13;
    }
    for (auto l : w->findChildren<QLabel *>()) {
        if (action == "Check" &&
            (l->text() == "Filesystem is clean" || l->text().startsWith("Scan complete.")))
            return 0;
        if (action == "Repair…" && l->text().startsWith("Repair completed"))
            return 0;
    }
    if (action == "Mount" || action == "Unmount") {
        auto items = w->findChild<QTreeWidget *>("volumes")->findItems(
            (udf ? "/dev/sdb1" : "/dev/sda1"), Qt::MatchExactly | Qt::MatchRecursive);
        if (items.size() == 1 && items[0]->text(4).isEmpty() == (action == "Unmount"))
            return 0;
    }
    return 14;
}
