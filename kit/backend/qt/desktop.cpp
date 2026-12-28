#include "audio.hpp"
#include "camera.hpp"
#include "texttools.hpp"
#include "controls.hpp"
#include <csignal>
#include "native.hpp"
#include "labels.hpp"
#include "appearance.hpp"
#include "../../flatlaunch.hpp"
namespace DK {
Frame *settings(QString page);
static Frame *preview(QString file) {
    auto w = new Frame(tr2("Preview", "معاينة"), 820, 620);
    auto load = [=] {
        auto path = QFileDialog::getOpenFileName(w, tr2("Open in Preview", "فتح في المعاينة"));
        if (path.isEmpty())
            return;
        launch(Dana::Tool::Preview, path);
        if (file.isEmpty())
            w->close();
    };
    w->command("file.open", "File", tr2("Open…", "فتح…"), "Meta+O", load);
    if (!file.isEmpty()) {
        auto open = button("", tr2("Open…", "فتح…"));
        open->setIcon(w->style()->standardIcon(QStyle::SP_DirOpenIcon));
        w->bar->addWidget(open);
        QObject::connect(open, &QToolButton::clicked, w, load);
    }
    w->command("view.close", "View", tr2("Close", "إغلاق"), "Space", [w] { w->close(); });
    if (file.isEmpty()) {
        w->body->setContentsMargins(18, 0, 18, 18);
        auto panel = new QFrame;
        panel->setObjectName("start");
        panel->setStyleSheet("QFrame#start{background:palette(base);border:1px solid "
                             "rgba(135,143,159,36);border-radius:17px;}");
        auto layout = new QVBoxLayout(panel);
        layout->setSpacing(13);
        layout->addStretch(2);
        auto logo = new QLabel;
        logo->setPixmap(glyph("Preview", 256).pixmap(102, 102));
        layout->addWidget(logo, 0, Qt::AlignHCenter);
        auto title = label(tr2("Open a document", "فتح مستند"));
        title->setStyleSheet("font-size:23px;font-weight:650;");
        title->setAlignment(Qt::AlignCenter);
        layout->addWidget(title);
        auto help =
            label(tr2("View images, PDFs and text files.", "اعرض الصور ومستندات PDF والملفات النصية."));
        help->setStyleSheet("color:palette(placeholder-text);");
        help->setAlignment(Qt::AlignCenter);
        layout->addWidget(help);
        auto open = new QPushButton(tr2("Choose a File…", "اختيار ملف…"));
        open->setObjectName("previewOpen");
        open->setDefault(true);
        open->setMinimumWidth(166);
        layout->addWidget(open, 0, Qt::AlignHCenter);
        QObject::connect(open, &QPushButton::clicked, w, load);
        layout->addStretch(3);
        w->body->addWidget(panel, 1);
        return w;
    }
    w->caption(QFileInfo(file).fileName());
    auto annotate = new QPushButton(tr2("Markup", "رسم وتوقيع"));
    w->bar->addWidget(annotate);
    QObject::connect(annotate, &QPushButton::clicked, w, [file] {
        QProcess::startDetached("dana-suite", {"annotate",file});
    });
    auto mime = QMimeDatabase().mimeTypeForFile(file);
    if (mime.inherits("text/plain")) {
        w->edit();
        w->openFile(file);
        w->editor->setReadOnly(true);
        return w;
    }
    auto l = label("");
    l->setAlignment(Qt::AlignCenter);
    w->body->addWidget(l);
    auto addRecognition = [=](std::function<QImage()> pixels) {
        auto send = [=] {
            if (!prefs().value("liveText", true).toBool()) {
                QMessageBox::information(
                    w, tr2("Live Text", "النص الحي"),
                    tr2("Enable Live Text in Language & Region.", "فعّل النص الحي في اللغة والمنطقة."));
                return;
            }
            auto img = pixels();
            if (!img.isNull())
                liveText(w, img);
        };
        auto action = push(w->bar, tr2("Live Text", "النص الحي"), send);
        action->setObjectName("recognizeText");
        w->command("view.liveText", "View", tr2("Live Text", "النص الحي"), "Meta+Shift+L", send);
        return action;
    };
    if (mime.name() == "application/pdf") {
        auto pages = new QSpinBox;
        pages->setObjectName("pdfPage");
        pages->setAccessibleName(tr2("Page", "الصفحة"));
        pages->setRange(1, 1);
        pages->setKeyboardTracking(false);
        auto prev = push(w->bar, "‹", [=] { pages->stepDown(); });
        w->bar->addWidget(pages);
        auto next = push(w->bar, "›", [=] { pages->stepUp(); });
        auto renderedPage = std::make_shared<QImage>();
        auto recognize = addRecognition([=] { return *renderedPage; });
        recognize->setEnabled(false);
        auto render = [=] {
            int page = pages->value();
            prev->setEnabled(page > 1);
            next->setEnabled(page < pages->maximum());
            auto pr = new QProcess(l);
            l->setText(tr2("Loading…", "جارٍ التحميل…"));
            QObject::connect(pr, &QProcess::errorOccurred, l, [=](auto error) {
                if (error == QProcess::FailedToStart) {
                    if (page == pages->value())
                        l->setText(pr->errorString());
                    pr->deleteLater();
                }
            });
            QObject::connect(pr, &QProcess::finished, l, [=](int code, QProcess::ExitStatus exit) {
                pr->deleteLater();
                if (page != pages->value())
                    return;
                QPixmap img;
                if (!code && exit == QProcess::NormalExit &&
                    img.loadFromData(pr->readAllStandardOutput(), "PNG")) {
                    *renderedPage = img.toImage();
                    recognize->setEnabled(true);
                    l->setPixmap(img.scaled(770, 530, Qt::KeepAspectRatio, Qt::SmoothTransformation));
                } else
                    l->setText(tr2("PDF preview unavailable", "معاينة PDF غير متاحة"));
            });
            pr->start("pdftoppm", {"-scale-to", "1250", "-f", QString::number(page), "-singlefile",
                                   "-png", QFileInfo(file).absoluteFilePath()});
        };
        auto delay = new QTimer(pages);
        delay->setSingleShot(true);
        QObject::connect(delay, &QTimer::timeout, l, render);
        QObject::connect(pages, &QSpinBox::valueChanged, l, [=] {
            *renderedPage = {};
            recognize->setEnabled(false);
            for (auto p : l->findChildren<QProcess *>())
                if (p->state() != QProcess::NotRunning)
                    p->kill();
            delay->start(100);
        });
        w->command("view.next", "View", tr2("Next page", "الصفحة التالية"), "PgDown",
                   [=] { pages->stepUp(); });
        w->command("view.previous", "View", tr2("Previous page", "الصفحة السابقة"), "PgUp",
                   [=] { pages->stepDown(); });
        auto info = new QProcess(w);
        auto env = QProcessEnvironment::systemEnvironment();
        env.insert("LC_ALL", "C");
        info->setProcessEnvironment(env);
        QObject::connect(info, &QProcess::finished, w, [=](int, QProcess::ExitStatus) {
            auto result = QString::fromUtf8(info->readAllStandardOutput());
            int total = QRegularExpression("(?m)^Pages:[ ]+([0-9]+)").match(result).captured(1).toInt();
            if (total > 0) {
                pages->setMaximum(total);
                pages->setSuffix(" / " + QString::number(total));
                next->setEnabled(total > 1);
            }
        });
        info->start("pdfinfo", {QFileInfo(file).absoluteFilePath()});
        render();
    } else if (mime.name().startsWith("image/")) {
        QImageReader reader(file);
        reader.setAutoTransform(true);
        auto img = reader.read();
        if (img.isNull()) {
            l->setText(reader.errorString());
            return w;
        }
        auto scroll = new QScrollArea;
        scroll->setAlignment(Qt::AlignCenter);
        scroll->setFrameShape(QFrame::NoFrame);
        l->setObjectName("imageCanvas");
        w->body->removeWidget(l);
        scroll->setWidget(l);
        w->body->addWidget(scroll, 1);
        auto z = new QSpinBox;
        z->setRange(1, 400);
        z->setSuffix("%");
        z->setAccessibleName(tr2("Zoom", "تكبير"));
        z->setValue(
            prefs().value("actualSize").toBool()
                ? 100
                : qBound(1, int(100 * std::min({1., 760. / img.width(), 500. / img.height()})), 100));
        auto turns = std::make_shared<int>(0);
        auto render = [=] {
            auto size = img.size() * (double(z->value()) / 100.);
            size = size.expandedTo({1, 1});
            if (qint64(size.width()) * size.height() > 32000000)
                size = size.scaled(5400, 5400, Qt::KeepAspectRatio);
            auto display = img.scaled(size, Qt::KeepAspectRatio, Qt::SmoothTransformation);
            if (*turns)
                display = display.transformed(QTransform().rotate(90 * (*turns)));
            l->setPixmap(QPixmap::fromImage(display));
            l->resize(display.size());
        };
        QObject::connect(z, &QSpinBox::valueChanged, w, render);
        w->bar->addWidget(z);
        auto tool = [=](QString id, QString key, QString text, QString title,
                        std::function<void()> fn) {
            auto b = button(text, title);
            w->bar->addWidget(b);
            QObject::connect(b, &QToolButton::clicked, w, fn);
            w->command(id, "View", title, key, fn);
        };
        tool("view.rotate", "Meta+R", "↻", tr2("Rotate right", "تدوير لليمين"), [=] {
            *turns = (*turns + 1) % 4;
            render();
        });
        tool("view.fit", "Meta+0", "⤢", tr2("Fit image", "ملاءمة الصورة"), [=] {
            auto s = scroll->viewport()->size();
            if (*turns % 2)
                s.transpose();
            z->setValue(int(
                100 * std::min(double(s.width()) / img.width(), double(s.height()) / img.height())));
        });
        tool("view.actual", "Meta+1", "1∶1", tr2("Actual size", "الحجم الفعلي"),
             [=] { z->setValue(100); });
        addRecognition([=]{return img.transformed(QTransform().rotate(90*(*turns)));});
        w->command("view.copy", "Edit", tr2("Copy image", "نسخ الصورة"), "Meta+C", [=] {
            qApp->clipboard()->setImage(img.transformed(QTransform().rotate(90 * (*turns))));
        });
        render();
    } else
        l->setText(mime.comment() + "\n" + QLocale().formattedDataSize(QFileInfo(file).size()));
    return w;
}
class CaptureWatch : public QObject {
    Q_OBJECT
  public:
    bool blocked = true;
    QJsonArray windows;
    std::function<void()> stop;
    explicit CaptureWatch(QObject *parent) : QObject(parent) {
        auto bus = QDBusConnection::sessionBus();
        bus.connect("org.danaos.Compat", "/Compat", "org.danaos.Compat", "Changed", this,
                    SLOT(state(QString)));
        auto watcher = new QDBusServiceWatcher("org.danaos.Compat", bus,
                                               QDBusServiceWatcher::WatchForOwnerChange, this);
        connect(watcher, &QDBusServiceWatcher::serviceOwnerChanged, this, [this] {
            state({});
            refresh();
        });
        refresh();
    }
    void refresh() {
        auto msg = QDBusMessage::createMethodCall("org.danaos.Compat", "/Compat", "org.danaos.Compat",
                                                  "Snapshot");
        QDBusReply<QString> result = QDBusConnection::sessionBus().call(msg, QDBus::Block, 400);
        state(result.value());
    }
  public slots:
    void state(QString json) {
        auto snap = QJsonDocument::fromJson(json.toUtf8()).object();
        blocked = snap["inhibited"].toBool(true);
        windows = snap["windows"].toArray();
        if (blocked && stop)
            stop();
    }
};
static Frame *capture() {
    auto w = new Frame(tr2("Screen Capture", "التقاط الشاشة"), 600, 554);
    auto box = w->body;
    box->setContentsMargins(24, 8, 24, 22);
    box->setSpacing(10);
    auto overview = new QHBoxLayout;
    auto art = new QLabel;
    art->setPixmap(glyph("Capture", 128).pixmap(58, 58));
    overview->addWidget(art);
    auto kind = label(tr2("Screenshots & Recording", "لقطات الشاشة والتسجيل"));
    kind->setStyleSheet("font-size:19px;font-weight:650;padding:8px;");
    overview->addWidget(kind, 1);
    box->addLayout(overview);
    auto options = new QWidget;
    options->setObjectName("captureOptions");
    options->setStyleSheet("QWidget#captureOptions{background:palette(base);border-radius:16px;border:"
                           "1px solid rgba(120,142,165,48);} QCheckBox{padding:4px;}");
    auto form = new QFormLayout(options);
    form->setContentsMargins(18, 14, 18, 14);
    form->setVerticalSpacing(9);
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    auto area = new QCheckBox(tr2("Select a region", "تحديد منطقة"));
    auto output = new QComboBox(options);
    for (auto screen : qApp->screens())
        output->addItem(screen->name());
    if (output->count() > 1)
        form->addRow(tr2("Screen", "الشاشة"), output);
    else
        output->hide();
    QObject::connect(area, &QCheckBox::toggled, output, &QWidget::setDisabled);
    auto mic = new QCheckBox(tr2("Record microphone audio", "تسجيل صوت الميكروفون"));
    auto window = new QComboBox;
    window->addItem(tr2("Full screen or selection", "كامل الشاشة أو التحديد"), 0);
    form->addRow(tr2("Visible area", "المنطقة المرئية"), window);
    mic->setObjectName("includeAudio");
    auto sources = new QComboBox;
    sources->setObjectName("recordingSource");
    sources->setAccessibleName(tr2("Microphone", "الميكروفون"));
    sources->addItem(tr2("System default", "افتراضي النظام"), QString());
    sources->setEnabled(false);
    auto micStatus = label("");
    micStatus->hide();
    form->addRow(mic, sources);
    form->addRow(micStatus);
    QObject::connect(mic, &QCheckBox::toggled, w, [=](bool on) {
        sources->setEnabled(on);
        micStatus->setVisible(on);
        if (on)
            loadAudioDevices(w, sources, micStatus, true);
    });
    auto pointer = new QCheckBox(tr2("Include pointer in PNG", "إظهار المؤشر في الصورة"));
    auto copy = new QCheckBox(tr2("Copy PNG to clipboard", "نسخ الصورة إلى الحافظة"));
    copy->setObjectName("copyCapture");
    auto destination =
        new QPushButton(tr2("Save in default folders…", "الحفظ في المجلدات الافتراضية…"));
    destination->setObjectName("captureDestination");
    QObject::connect(destination, &QPushButton::clicked, w, [=] {
        auto path = QFileDialog::getExistingDirectory(w, tr2("Save captures in", "حفظ اللقطات في"),
                                                      destination->property("folder").toString());
        if (path.isEmpty())
            return;
        destination->setProperty("folder", path);
        destination->setToolTip(path);
        destination->setText(tr2("Save in ", "الحفظ في ") + Locations().title(path).left(25));
    });
    form->addRow(destination);
    auto timer = new QSpinBox;
    timer->setRange(0, 60);
    timer->setObjectName("captureTimer");
    timer->setValue(prefs().value("captureSeconds", 2).toInt());
    pointer->setChecked(prefs().value("capturePointer").toBool());
    form->addRow(tr2("Delay in seconds", "التأخير بالثواني"), timer);
    form->addRow(area);
    form->addRow(pointer);
    form->addRow(copy);
    box->addWidget(options);
    auto status = label(tr2("Captures include anything covering the selected area. Audio is optional.",
                            "تشمل اللقطة أي نافذة تغطّي المنطقة المحددة. تسجيل الصوت اختياري."));
    box->addWidget(status);
    auto actions = new QHBoxLayout;
    box->addLayout(actions);
    auto markup=push(actions,tr2("Markup","رسم وتوقيع"),[w] {
        auto f=w->property("lastCapture").toString();
        if(!f.isEmpty())QProcess::startDetached("dana-suite",{"annotate",f});
    });
    markup->hide();
    auto recorder = new QProcess(w);
    auto watch = new CaptureWatch(w);
    for (auto raw : watch->windows) {
        auto item = raw.toObject();
        if (!item["minimized"].toBool() &&
            item["pid"].toInteger() != QCoreApplication::applicationPid())
            window->addItem(appTitle(item["app"].toString(), item["app"].toString()) + "  #" +
                                QString::number(item["id"].toInt()),
                            item["id"].toInt());
    }
    QObject::connect(window, &QComboBox::currentIndexChanged, w, [=](int i) {
        if (i)
            area->setChecked(false);
        area->setEnabled(!i && !QStandardPaths::findExecutable("slurp").isEmpty());
        output->setDisabled(i);
    });
    auto cancelled = std::make_shared<bool>(false);
    auto stop = new QPushButton(tr2("Stop recording", "إيقاف التسجيل"));
    stop->hide();
    box->addWidget(stop);
    auto finish = [=](QString text) {
        w->showNormal();
        options->setEnabled(true);
        stop->hide();
        status->setText(text);
    };
    auto interrupt = [=] {
        if (recorder->state() == QProcess::Running && recorder->processId() > 1) {
            ::kill(pid_t(recorder->processId()), SIGINT);
            status->setText(tr2("Saving recording…", "جارٍ حفظ التسجيل…"));
        }
    };
    watch->stop = [=] {
        *cancelled = true;
        interrupt();
    };
    QObject::connect(stop, &QPushButton::clicked, w, interrupt);
    w->guard = [=] {
        if (recorder->state() == QProcess::NotRunning)
            return true;
        interrupt();
        return false;
    };
    QObject::connect(recorder, &QProcess::errorOccurred, w, [=](auto err) {
        if (err == QProcess::FailedToStart)
            finish(recorder->errorString());
    });
    QObject::connect(recorder, &QProcess::started, w, [=] {
        if (watch->blocked || *cancelled) {
            interrupt();
            return;
        }
        status->setText(tr2("● Recording", "● جارٍ التسجيل"));
        stop->show();
    });
    QObject::connect(recorder, &QProcess::finished, w, [=](int code, QProcess::ExitStatus exit) {
        auto file = recorder->arguments().last();
        auto error = QString::fromUtf8(recorder->readAllStandardError()).right(220);
        finish(!code && exit == QProcess::NormalExit && QFileInfo(file).size() > 0
                   ? file
                   : tr2("Recording failed ", "تعذّر التسجيل ") + error);
    });
    auto begin = [=](bool video) {
        if (!options->isEnabled())
            return;
        watch->refresh();
        if (watch->blocked) {
            finish(tr2("DanaOS session unavailable or locked", "الجلسة غير متاحة أو مقفلة"));
            return;
        }
        *cancelled = false;
        auto path = QStandardPaths::writableLocation(video ? QStandardPaths::MoviesLocation
                                                           : QStandardPaths::PicturesLocation);
        if (!destination->property("folder").toString().isEmpty())
            path = destination->property("folder").toString();
        if (path.isEmpty() || !QDir().mkpath(path)) {
            finish(tr2("Destination unavailable", "المجلد غير متاح"));
            return;
        }
        auto file = path + "/Dana-" + QDateTime::currentDateTime().toString("yyyyMMdd-HHmmss-zzz") +
                    "-" + QUuid::createUuid().toString(QUuid::Id128).left(6) +
                    (video ? ".webm" : ".png");
        options->setEnabled(false);
        w->hide();
        auto start = [=](bool ok, QString geometry) {
            if (!ok || (area->isChecked() && geometry.isEmpty())) {
                finish(tr2("Selection cancelled", "أُلغي التحديد"));
                return;
            }
            QTimer::singleShot(180 + timer->value() * 1000, w, [=] {
                watch->refresh();
                if (*cancelled || watch->blocked) {
                    finish(tr2("Capture cancelled", "أُلغي الالتقاط"));
                    return;
                }
                QStringList args;
                if (auto id = window->currentData().toInt()) {
                    QString rect;
                    for (auto raw : watch->windows) {
                        auto v = raw.toObject();
                        if (v["id"].toInt() != id || v["minimized"].toBool())
                            continue;
                        int x = v["originX"].toInt() + v["x"].toInt(),
                            y = v["originY"].toInt() + v["y"].toInt();
                        QRect frame(x, y, v["width"].toInt(), v["height"].toInt());
                        for (auto screen : qApp->screens())
                            if (screen->name() == v["output"].toString() &&
                                screen->geometry().contains(frame))
                                rect = QString("%1,%2 %3x%4")
                                           .arg(x)
                                           .arg(y)
                                           .arg(frame.width())
                                           .arg(frame.height());
                    }
                    if (rect.isEmpty()) {
                        finish(tr2("Window is no longer visible", "لم تعد النافذة ظاهرة"));
                        return;
                    }
                    args << "-g" << rect;
                } else if (!geometry.isEmpty())
                    args << "-g" << geometry;
                else if (output->count() > 1)
                    args << "-o" << output->currentText();
                if (video) {
                    w->show();
                    if (mic->isChecked()) {
                        auto device = sources->currentData().toString();
                        args << (device.isEmpty() ? QString("-a") : "--audio=" + device) << "-C"
                             << "libopus";
                    }
                    recorder->start("wf-recorder", args << "-D" << "-r" << "30" << "-x" << "yuv420p"
                                                        << "-c" << "libvpx-vp9" << "-f" << file);
                    recorder->closeWriteChannel();
                } else {
                    if (pointer->isChecked())
                        args << "-c";
                    run(w, "grim", args << file, status, [=](bool saved, QString err) {
                        if (saved && !watch->blocked && !*cancelled) {
                            w->setProperty("lastCapture",file);
                            markup->setIcon(QIcon(file));
                            markup->setIconSize(QSize(50,30));
                            markup->show();
                        }
                        if (saved && copy->isChecked() && !watch->blocked && !*cancelled)
                            qApp->clipboard()->setImage(QImage(file));
                        finish(saved ? file : tr2("Capture failed ", "تعذّر الالتقاط ") + err.left(180));
                    });
                }
            });
        };
        if (area->isChecked())
            run(w, "slurp", {}, status, start);
        else
            start(true, {});
    };
    auto still = push(actions, tr2("Save PNG", "حفظ صورة"), [=] { begin(false); });
    auto video = push(actions, tr2("Record WebM", "تسجيل فيديو"), [=] { begin(true); });
    still->setDefault(true);
    still->setObjectName("still");
    video->setObjectName("video");
    stop->setObjectName("stopRecording");
    bool wayland = qApp->platformName() == "wayland";
    area->setEnabled(!QStandardPaths::findExecutable("slurp").isEmpty());
    still->setEnabled(wayland && !QStandardPaths::findExecutable("grim").isEmpty());
    video->setEnabled(wayland && !QStandardPaths::findExecutable("wf-recorder").isEmpty());
    if (!wayland)
        status->setText(tr2("Requires Wayland", "يتطلب Wayland"));
    return w;
}
static Frame *software() {
    auto w = new Frame(tr2("Software", "متجر البرامج"), 942, 604);
    auto split = new QHBoxLayout;
    w->body->addLayout(split);
    split->setContentsMargins(9, 0, 17, 12);
    split->setSpacing(14);
    auto sidebar = new QFrame;
    sidebar->setObjectName("storeNav");
    sidebar->setFixedWidth(197);
    sidebar->setStyleSheet(
        "QFrame#storeNav{background:rgba(136,159,203,33);border-radius:16px;}"
        "QPushButton{text-align:left;padding:9px 12px;border-radius:10px;background:transparent;}"
        "QPushButton:hover{background:rgba(126,142,166,48);}QPushButton:checked{background:palette("
        "highlight);color:white;}");
    auto navigation = new QVBoxLayout(sidebar);
    auto icon = new QLabel;
    icon->setPixmap(glyph("Software", 144).pixmap(64, 64));
    navigation->addWidget(icon, 0, Qt::AlignHCenter);
    auto library = label(tr2("My Library", "مكتبتي"));
    library->setStyleSheet("padding:10px;font-weight:650;font-size:16px;");
    navigation->addWidget(library);
    push(navigation,tr2("Dana applications","تطبيقات دانة"),[w]{
        auto dlg=new QDialog(w);
        dlg->setAttribute(Qt::WA_DeleteOnClose);
        dlg->setWindowTitle(tr2("Dana applications","تطبيقات دانة"));
        dlg->resize(620,510);
        auto panel=new QVBoxLayout(dlg);
        auto find=new QLineEdit;
        find->setPlaceholderText(tr2("Find a local application","البحث في تطبيقات دانة"));
        panel->addWidget(find);
        auto category=new QComboBox;
        category->addItem(tr2("All categories","كل الفئات"),QString());
        panel->addWidget(category);
        auto view=new QListWidget;
        view->setIconSize(QSize(38,38));
        panel->addWidget(view);
        QFile registry("/usr/share/danaos/entries.tsv");
        const QMap<QString,QString> groups{
            {"Network",tr2("Internet","الإنترنت")},{"AudioVideo",tr2("Media","الوسائط")},
            {"Office",tr2("Productivity","الإنتاجية")},{"System",tr2("System","النظام")},
            {"Graphics",tr2("Graphics","الرسومات")},{"Utility",tr2("Utilities","الأدوات")},
            {"Development",tr2("Development","التطوير")},{"Education",tr2("Education","التعليم")},
            {"Accessibility",tr2("Accessibility","تسهيلات الاستخدام")}};
        if(registry.open(QIODevice::ReadOnly))while(!registry.atEnd()){
            auto e=QString::fromUtf8(registry.readLine()).trimmed().split('\t');
            if(e.size()!=6)continue;
            if(category->findData(e[4])<0)category->addItem(groups.value(e[4],e[4]),e[4]);
            auto item=new QListWidgetItem(QIcon::fromTheme("org.danaos."+e[1]),e[rtl()?3:2]+"    ·    "+e[rtl()?2:3],view);
            item->setData(Qt::UserRole,e[1]);item->setData(Qt::UserRole+1,e[4]);
        }
        auto filter=[=]{for(int i=0;i<view->count();++i){auto item=view->item(i);item->setHidden(!item->text().contains(find->text(),Qt::CaseInsensitive)||(category->currentIndex()!=0&&item->data(Qt::UserRole+1)!=category->currentData()));}};
        QObject::connect(find,&QLineEdit::textChanged,dlg,filter);
        QObject::connect(category,&QComboBox::currentIndexChanged,dlg,filter);
        auto launch=[=]{if(auto item=view->currentItem();item&&!item->isHidden())QProcess::startDetached("dana-suite",{item->data(Qt::UserRole).toString()});};
        QMap<QString,QString> notes;
        QFile data("/usr/share/danaos/details.tsv");
        if (data.open(QIODevice::ReadOnly)) {
            while (!data.atEnd()) {
                auto line = QString::fromUtf8(data.readLine()).trimmed().split('\t');
                if (line.size() == 3)
                    notes.insert(line[0], line[rtl()?2:1]);
            }
        }
        auto detail = [=] {
            auto item = view->currentItem();
            if (!item || item->isHidden())
                return;
            auto key = item->data(Qt::UserRole).toString();
            auto dialog = new QDialog(dlg);
            dialog->setObjectName("storeDetails");
            dialog->setAttribute(Qt::WA_DeleteOnClose);
            dialog->setWindowTitle(item->text());
            auto layout = new QVBoxLayout(dialog);
            auto info = label(groups.value(item->data(Qt::UserRole+1).toString()) + "   ·   " +
                              tr2("Installed", "مثبّت"));
            layout->addWidget(info);
            auto text = label(notes.value(key));
            text->setWordWrap(true);
            text->setMaximumWidth(590);
            layout->addWidget(text);
            auto image = new QLabel;
            auto screenshot = QPixmap("/usr/share/danaos/previews/" + key + (rtl()?"-ar.png":"-en.png"));
            if (!screenshot.isNull()) {
                image->setPixmap(screenshot.scaled(QSize(590,360),Qt::KeepAspectRatio,Qt::SmoothTransformation));
                image->setAccessibleName(tr2("Preview of ", "معاينة ") + item->text());
                layout->addWidget(image, 1, Qt::AlignCenter);
            } else {
                delete image;
            }
            push(layout, tr2("Open application","فتح التطبيق"), [=]{
                QProcess::startDetached("dana-suite", {key});
            });
            dialog->show();
        };
        QObject::connect(view,&QListWidget::itemActivated,dlg,detail);
        push(panel, tr2("Details and screenshot","التفاصيل ولقطة الشاشة"),detail)->setObjectName("storeShowDetails");
        if (view->count())
            view->setCurrentRow(0);
        push(panel,tr2("Open selected application","فتح التطبيق المحدد"),launch);
        dlg->show();
    })->setObjectName("storeDanaApps");
    split->addWidget(sidebar);
    auto area = new QVBoxLayout;
    split->addLayout(area, 1);
    area->setContentsMargins(0, 6, 0, 4);
    area->setSpacing(10);
    auto query = new QLineEdit;
    query->setObjectName("storeQuery");
    query->setPlaceholderText(
        tr2("Flatpak application ID or search", "معرّف التطبيق أو بحث في Flatpak"));
    query->setClearButtonEnabled(true);
    area->addWidget(query);
    auto remote = new QComboBox;
    remote->setAccessibleName(tr2("Installation source", "مصدر التثبيت"));
    auto sources = new QHBoxLayout;
    area->addLayout(sources);
    sources->addWidget(label(tr2("Source", "المصدر")));
    sources->addWidget(remote, 1);
    auto log = new QPlainTextEdit;
    log->setReadOnly(true);
    log->setMaximumBlockCount(120);
    log->setStyleSheet(
        "QPlainTextEdit{border:0;border-radius:15px;background:palette(base);padding:14px;}");
    log->setLayoutDirection(Qt::LeftToRight);
    auto results = new QTreeWidget;
    results->setObjectName("softwareResults");
    results->setRootIsDecorated(false);
    results->setStyleSheet("QTreeWidget{background:palette(base);padding:7px;border-radius:14px;}"
                           "QTreeWidget::item{height:39px;padding:0 4px;}");
    results->setIconSize({32, 32});
    results->setSelectionMode(QAbstractItemView::SingleSelection);
    results->setEditTriggers(QAbstractItemView::NoEditTriggers);
    results->setUniformRowHeights(true);
    results->setAlternatingRowColors(true);
    results->setHeaderLabels({tr2("Application", "التطبيق"), tr2("App ID", "معرّف التطبيق"),
                              tr2("Version", "الإصدار"), tr2("Source", "المصدر")});
    results->header()->setStretchLastSection(false);
    results->header()->setSectionResizeMode(1, QHeaderView::Stretch);
    results->setColumnWidth(0, 174);
    if (!prefs().value("showAppIds", true).toBool()) {
        results->setColumnHidden(1, true);
        results->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    }
    auto pages = new QStackedWidget;
    pages->addWidget(log);
    pages->addWidget(results);
    auto empty = new QWidget;
    auto center = new QVBoxLayout(empty);
    auto graphic = new QLabel;
    graphic->setPixmap(glyph("Software", 192).pixmap(72, 72));
    center->addStretch();
    center->addWidget(graphic, 0, Qt::AlignHCenter);
    auto emptyTitle = label(tr2("No applications found", "لم يُعثر على تطبيقات"));
    emptyTitle->setStyleSheet("font-size:18px;font-weight:600;padding:8px;");
    center->addWidget(emptyTitle, 0, Qt::AlignHCenter);
    auto emptyHint = label(
        tr2("Search by name or check your Flatpak sources.", "ابحث بالاسم أو راجع مصادر Flatpak."));
    emptyHint->setAlignment(Qt::AlignCenter);
    center->addWidget(emptyHint);
    center->addStretch();
    pages->addWidget(empty);
    area->addWidget(pages, 1);
    auto launch = new QPushButton(tr2("Launch", "تشغيل"));
    launch->setObjectName("launchApp");
    sources->addWidget(launch);
    auto filter = new QLineEdit;
    filter->setObjectName("appFilter");
    filter->setClearButtonEnabled(true);
    filter->setPlaceholderText(tr2("Filter results", "تصفية النتائج"));
    sources->addWidget(filter, 1);
    QObject::connect(filter, &QLineEdit::textChanged, results, [=](QString term) {
        for (int i = 0; i < results->topLevelItemCount(); i++) {
            auto item = results->topLevelItem(i);
            auto text = item->text(0) + " " + item->text(1) + " " + item->text(3) + " " +
                        item->data(0, Qt::UserRole).toString();
            item->setHidden(!text.contains(term.trimmed(), Qt::CaseInsensitive));
        }
    });
    QObject::connect(results, &QTreeWidget::currentItemChanged, w, [=](QTreeWidgetItem *item) {
        if (!item)
            return;
        query->setText(item->text(1));
        const auto origins = item->text(3).split(',', Qt::SkipEmptyParts);
        for (const auto &origin : origins) {
            int index = remote->findText(origin.trimmed());
            if (index >= 0) {
                remote->setCurrentIndex(index);
                break;
            }
        }
    });
    auto bar = new QGridLayout;
    area->addLayout(bar);
    auto status = label("");
    status->setObjectName("storeStatus");
    auto progress = new QProgressBar;
    progress->setObjectName("storeProgress");
    progress->setAccessibleName(tr2("Download and installation", "التنزيل والتثبيت"));
    progress->setFixedHeight(7);
    progress->setTextVisible(false);
    progress->hide();
    area->addWidget(progress);
    area->addWidget(status);
    auto categories = new QButtonGroup(w);
    w->guard = [=] {
        for (auto proc : w->findChildren<QProcess *>()) {
            if (proc->state() != QProcess::NotRunning &&
                QStringList{"install", "uninstall", "update", "remote-add"}.contains(
                    proc->arguments().value(0))) {
                status->setText(tr2("Wait for this operation to finish.", "انتظر حتى تكتمل العملية."));
                return false;
            }
        }
        return true;
    };
    auto busy = [=](bool running) {
        for (auto b : w->findChildren<QPushButton *>())
            b->setEnabled(!running);
        remote->setEnabled(!running);
        results->setEnabled(!running);
        query->setEnabled(!running);
        filter->setEnabled(!running);
        progress->setVisible(running);
        if (running)
            progress->setRange(0, 0);
    };
    auto showOutput = [=](bool ok, const QString &out, bool table) {
        pages->setCurrentWidget(log);
        log->setPlainText(out);
        if (ok && table) {
            filter->clear();
            results->clear();
            const auto lines = out.split('\n', Qt::SkipEmptyParts);
            const TileTheme theme;
            for (const auto &line : lines) {
                const auto fields = line.split('\t');
                if (fields.size() >= 4 && !fields[0].isEmpty()) {
                    auto row = new QTreeWidgetItem(
                        results, {appTitle(fields[0], fields[1]), fields[0], fields[2], fields[3]});
                    row->setData(0, Qt::UserRole, fields[1]);
                    auto art = theme.render(fields[0], QIcon::fromTheme(fields[0]));
                    row->setIcon(0, art.isNull() ? glyph("Software", 48) : QIcon(art));
                    row->setToolTip(0, fields[1] + "  ·  " + fields[0]);
                }
            }
            if (results->topLevelItemCount())
                pages->setCurrentWidget(results);
            else if (out.isEmpty())
                pages->setCurrentWidget(empty);
        }
        status->setText(ok ? tr2("Done", "تم") : tr2("Flatpak failed", "تعذّرت العملية"));
    };
    auto featured = [=] {
        // Local suggestions never register a repository or access the network.
        showOutput(true, "org.videolan.VLC\tVLC\t—\tflathub\n"
                         "org.libreoffice.LibreOffice\tLibreOffice\t—\tflathub\n"
                         "org.gimp.GIMP\tGIMP\t—\tflathub\n"
                         "org.inkscape.Inkscape\tInkscape\t—\tflathub", true);
        if (auto b = w->findChild<QPushButton *>("store.featured"))
            b->setChecked(true);
        status->setText(remote->findText("flathub") < 0
            ? tr2("Suggestions · Add Flathub to install these apps.",
                  "مقترحات · أضف Flathub لتثبيت هذه التطبيقات.")
            : tr2("Suggestions from Flathub", "مقترحات من Flathub"));
    };
    auto installed = [=](QString select = {}, QString completed = {}, bool initial = false) {
        if (auto b = w->findChild<QPushButton *>("store.list"))
            b->setChecked(true);
        busy(true);
        run(w, "flatpak", {"list", "--user", "--app", "--columns=application,name,version,origin"},
            status, [=](bool ok, QString out) {
                busy(false);
                showOutput(ok, out, true);
                if (initial && ok && out.isEmpty() &&
                    (remote->count() == 0 || remote->findText("flathub") >= 0)) {
                    featured();
                    return;
                }
                if (ok && !select.isEmpty()) {
                    const auto matches = results->findItems(select, Qt::MatchExactly, 1);
                    if (!matches.isEmpty()) {
                        results->setCurrentItem(matches.front());
                        results->scrollToItem(matches.front());
                        status->setText(completed + "  ·  " + matches.front()->text(0));
                    } else
                        status->setText(tr2("The app is missing from the installed list.",
                                            "لم يظهر التطبيق في قائمة المثبّتة."));
                } else if (ok && !completed.isEmpty())
                    status->setText(completed);
                if (ok && !remote->count())
                    status->setText(tr2("Add a user source to install apps.",
                                        "أضف مصدرًا لحسابك لتثبيت التطبيقات."));
            });
    };
    auto refresh = [=] {
        busy(true);
        run(w, "flatpak", {"remotes", "--user", "--columns=name"}, status, [=](bool ok, QString out) {
            remote->clear();
            if (!ok) {
                busy(false);
                showOutput(false, out, false);
                return;
            }
            remote->addItems(out.split('\n', Qt::SkipEmptyParts));
            installed({}, {}, true);
        });
    };
    auto op = [=](QString action) {
        if (!query->isEnabled())
            return;
        if (action == "featured") {
            featured();
            return;
        }
        if (action == "list") {
            installed();
            return;
        }
        auto id = query->text().trimmed();
        bool updates = action == "remote-ls", details = action == "details",
             selectedUpdate = action == "update-one";
        if (details)
            action = "info";
        if (selectedUpdate)
            action = "update";
        bool add = action == "remote-add";
        bool change = add || action == "update" || action == "install" || action == "uninstall";
        bool needsId = action == "search" || action == "install" || action == "uninstall" ||
                       action == "info" || action == "run" || action == "style" || selectedUpdate;
        if (needsId &&
            (id.isEmpty() ||
             (action != "search" &&
              !QRegularExpression(R"(^[a-zA-Z0-9_]+(\.[a-zA-Z0-9_-]+){2,}$)").match(id).hasMatch()))) {
            status->setText(tr2("Enter a full app ID", "أدخل معرّف التطبيق كاملًا"));
            return;
        }
        if (action == "run" || action == "style") {
            busy(true);
            run(w, "flatpak", {"info", "--user", "--show-ref", "--", id}, status,
                [=](bool ok, QString ref) {
                    busy(false);
                    if (!ok || !ref.startsWith("app/" + id + "/")) {
                        status->setText(tr2("Select an installed app.", "اختر تطبيقًا مثبّتًا."));
                        return;
                    }
                    if (action == "style") {
                        QMessageBox dialog(
                            QMessageBox::Question, tr2("Window Style", "نمط النافذة"),
                            id + "\n" +
                                tr2("Use the DanaOS window style for this app? Custom styles "
                                    "are preserved. Quit the app completely, then reopen it.",
                                    "استخدام مظهر دانة لهذا التطبيق؟ ستبقى ملفات "
                                    "التنسيق المخصصة محفوظة. أنهِ التطبيق بالكامل ثم افتحه مجددًا."),
                            QMessageBox::Cancel, w);
                        auto use = dialog.addButton(tr2("Use DanaOS", "استخدام مظهر دانة"),
                                                    QMessageBox::AcceptRole);
                        auto restore = dialog.addButton(tr2("Restore Default", "استعادة الافتراضي"),
                                                        QMessageBox::ResetRole);
                        dialog.exec();
                        if (dialog.clickedButton() != use && dialog.clickedButton() != restore)
                            return;
                        busy(true);
                        run(w, "/usr/libexec/danaos/dana-flat-style",
                            {dialog.clickedButton() == use ? "apply" : "restore", id}, status,
                            [=](bool changed, QString reason) {
                                busy(false);
                                status->setText(changed ? tr2("Quit the app completely, then reopen it.",
                                                              "أنهِ التطبيق بالكامل ثم افتحه مجددًا.")
                                                        : tr2("Could not change the window style.",
                                                              "تعذّر تغيير نمط النافذة."));
                                if (!changed) {
                                    pages->setCurrentWidget(log);
                                    log->setPlainText(reason);
                                }
                            });
                        return;
                    }
                    bool started = QProcess::startDetached("flatpak", flatpakArguments(id));
                    status->setText(started ? tr2("Launch requested", "أُرسل طلب التشغيل")
                                            : tr2("Could not launch app", "تعذّر تشغيل التطبيق"));
                });
            return;
        }
        QStringList args{action, "--user"};
        if (action == "search")
            args << "--columns=application,name,version,remotes";
        if (change && !add)
            args << "--noninteractive";
        if (add)
            args << "--if-not-exists" << "flathub" << "https://dl.flathub.org/repo/flathub.flatpakrepo";

        if (action == "remotes")
            args << "--show-details";
        if (action == "info" && !details)
            args << "--show-permissions";
        if (updates)
            args << "--updates" << "--app" << "--columns=application,name,version,origin";
        if (action == "install") {
            auto picks = w->findChild<QPushButton *>("store.featured");
            if (picks && picks->isChecked() && remote->findText("flathub") < 0) {
                w->findChild<QPushButton *>("store.remote-add")->click();
                return;
            }
            if (remote->currentText().isEmpty()) {
                status->setText(tr2("Choose a source", "اختر مصدرًا"));
                return;
            }
            args << "--" << remote->currentText() << id;
        } else if (needsId)
            args << "--" << id;
        if (change) {
            QString message;
            if (add)
                message = tr2("Add Flathub for this account?", "إضافة Flathub لهذا الحساب؟") +
                          "\nhttps://dl.flathub.org/repo/";
            else if (action == "install")
                message = tr2("Download and install for this account?",
                              "تنزيل التطبيق وتثبيته لهذا الحساب؟") +
                          "\n" + id + "  ·  " + remote->currentText();
            else if (action == "uninstall")
                message =
                    tr2("Remove this application from this account?", "إزالة التطبيق من هذا الحساب؟") +
                    "\n" + id;
            else
                message = selectedUpdate
                              ? tr2("Update this application?", "تحديث هذا التطبيق؟") + "\n" + id
                              : tr2("Update all user applications and runtimes?",
                                    "تحديث كل التطبيقات وبيئات التشغيل لهذا الحساب؟");
            QMessageBox confirm(QMessageBox::Question, tr2("Software", "متجر البرامج"), message,
                                QMessageBox::Yes | QMessageBox::No, w);
            confirm.setTextFormat(Qt::PlainText);
            confirm.setDefaultButton(action == "uninstall" ? QMessageBox::No : QMessageBox::Yes);
            confirm.button(QMessageBox::Yes)->setText(tr2("Continue", "متابعة"));
            confirm.button(QMessageBox::No)->setText(tr2("Cancel", "إلغاء"));
            if (confirm.exec() != QMessageBox::Yes)
                return;
        }
        busy(true);
        if (!change) {
            run(w, "flatpak", args, status, [=](bool ok, QString out) {
                busy(false);
                showOutput(ok, out, action == "search" || updates);
            });
            return;
        }
        const auto stage = action == "install"
                               ? tr2("Downloading and installing", "جارٍ التنزيل والتثبيت")
                           : action == "uninstall" ? tr2("Removing", "جارٍ الحذف")
                           : add                   ? tr2("Adding Flathub", "جارٍ إضافة Flathub")
                                                   : tr2("Updating", "جارٍ التحديث");
        const auto label =
            stage +
            ((action == "install" || action == "uninstall" || selectedUpdate) ? "  ·  " + id : "");
        status->setText(label);
        pages->setCurrentWidget(log);
        log->clear();
        log->setPlaceholderText(label);
        auto proc = new QProcess(w);
        proc->setProcessChannelMode(QProcess::MergedChannels);
        // Flatpak emits a line per operation on pipes. Stay indeterminate
        // unless the current operation actually supplies a percentage.
        auto buffer = std::make_shared<QByteArray>();
        auto drain = [=](bool final) {
            buffer->append(proc->readAll());
            if (buffer->size() > 65536)
                *buffer = buffer->right(65536);
            auto end =
                final ? buffer->size() : qMax(buffer->lastIndexOf('\n'), buffer->lastIndexOf('\r')) + 1;
            if (end < 1)
                return;
            auto text = QString::fromUtf8(buffer->left(end)).replace('\r', '\n').trimmed();
            buffer->remove(0, end);
            if (text.isEmpty())
                return;
            log->appendPlainText(text);
            auto last = text.section('\n', -1);
            static const QRegularExpression percent(R"(\b(\d{1,3})%)");
            auto match = percent.match(last);
            if (match.hasMatch() && match.captured(1).toInt() <= 100) {
                progress->setRange(0, 100);
                progress->setValue(match.captured(1).toInt());
                status->setText(label + "  " + match.captured(0));
            } else {
                progress->setRange(0, 0);
                status->setText(label);
            }
        };
        QObject::connect(proc, &QProcess::readyRead, w, [=] { drain(false); });
        QObject::connect(proc, &QProcess::errorOccurred, w, [=](QProcess::ProcessError error) {
            if (error != QProcess::FailedToStart)
                return;
            busy(false);
            showOutput(false, proc->errorString(), false);
            proc->deleteLater();
        });
        QObject::connect(proc, &QProcess::finished, w, [=](int code, QProcess::ExitStatus exit) {
            drain(true);
            proc->deleteLater();
            busy(false);
            if (code || exit != QProcess::NormalExit) {
                status->setText(tr2("Operation failed. See details above, then retry.",
                                    "تعذّرت العملية. راجع التفاصيل أعلاه ثم أعد المحاولة."));
                return;
            }
            if (add) {
                refresh();
                return;
            }
            if (action == "install") {
                const auto done = tr2("Installed", "تم التثبيت");
                if (!prefs().value("autoWindowStyle", true).toBool() ||
                    prefs().value("increaseContrast").toBool()) {
                    installed(id, done);
                    return;
                }
                // Finish the per-user profile before enabling the first Launch.
                // A styling error must never report a failed Flatpak transaction.
                busy(true);
                run(w, "/usr/libexec/danaos/dana-flat-style", {"auto", id}, status,
                    [=](bool ok, QString) {
                        installed(id, ok ? done : tr2("Installed with original style",
                                                       "تم التثبيت بالمظهر الأصلي"));
                    });
            } else if (action == "uninstall") {
                query->clear();
                installed({}, tr2("Application removed", "تمت إزالة التطبيق"));
            } else
                installed(selectedUpdate ? id : QString(), tr2("Update complete", "اكتمل التحديث"));
        });
        proc->start("flatpak", args);
        proc->closeWriteChannel();
    };
    QObject::connect(launch, &QPushButton::clicked, w, [=] { op("run"); });
    int i = 0;
    auto add = [&](QString name, QString text) {
        auto b = new QPushButton(text);
        b->setObjectName("store." + name);
        if (QStringList{"featured", "search", "list", "remotes", "remote-ls", "remote-add", "update"}.contains(
                name)) {
            if (name == "update")
                navigation->addStretch();
            if (name != "remote-add" && name != "update") {
                b->setCheckable(true);
                categories->addButton(b);
                b->setChecked(name == "list");
            }
            navigation->addWidget(b);
        } else {
            if (name == "install")
                b->setDefault(true);
            bar->addWidget(b, i / 3, i % 3);
            ++i;
        }
        QObject::connect(b, &QPushButton::clicked, w, [=] { op(name); });
        return b;
    };
    add("featured", tr2("Discover", "استكشف"));
    auto searchButton = add("search", tr2("Search", "بحث"));
    add("list", tr2("Installed", "المثبّتة"));
    add("info", tr2("Permissions", "الأذونات"));
    add("remotes", tr2("Sources", "المصادر"));
    add("details", tr2("Details", "التفاصيل"))->setObjectName("appDetails");
    add("remote-ls", tr2("Available updates", "التحديثات المتاحة"))->setObjectName("appUpdates");
    add("update-one", tr2("Update selected", "تحديث المحدد"));
    add("install", tr2("Install", "تثبيت"));
    add("uninstall", tr2("Uninstall", "إزالة"));
    add("update", tr2("Update all", "تحديث الكل"));
    add("remote-add", tr2("Add Flathub", "إضافة Flathub"));
    add("style", tr2("Window Style…", "نمط النافذة…"))->setObjectName("windowStyle");
    if (QStandardPaths::findExecutable("flatpak").isEmpty()) {
        status->setText(tr2("Flatpak is unavailable", "خدمة Flatpak غير متاحة"));
        busy(true);
    } else
        refresh();
    QObject::connect(query, &QLineEdit::returnPressed, searchButton, &QPushButton::click);
    return w;
}
Frame *utility(Dana::Tool tool, QString arg) {
    switch (tool) {
    case Dana::Tool::Camera:
        return camera(arg == "--magnifier");
    case Dana::Tool::Disks:
        return disks();
    case Dana::Tool::Settings:
        return settings(arg);
    case Dana::Tool::Preview:
        return preview(arg);
    case Dana::Tool::Capture:
        return capture();
    case Dana::Tool::Software:
        return software();
    default:
        return nullptr;
    }
}
} // namespace DK

#include "desktop.moc"
