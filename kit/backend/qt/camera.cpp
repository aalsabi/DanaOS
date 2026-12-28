#include "camera.hpp"

namespace DK {
namespace {
constexpr int widthPx = 960, heightPx = 540, frameBytes = widthPx * heightPx * 3;

QList<CameraSource> devices() {
    QList<CameraSource> list;
    const QRegularExpression deviceName("^video[0-9]+$");
    for (auto id : QDir("/dev").entryList({"video*"}, QDir::System | QDir::NoSymLinks)) {
        if (!deviceName.match(id).hasMatch())
            continue;
        QFile title("/sys/class/video4linux/" + id + "/name");
        auto name =
            title.open(QIODevice::ReadOnly) ? QString::fromUtf8(title.readLine()).trimmed() : QString{};
        list.append(CameraSource{name.isEmpty() ? id : name + " (" + id + ")",
                                 {"v4l2src", "device=/dev/" + id, "!", "decodebin"}});
    }
    return list;
}

QString outputPath(bool movie) {
    auto root = QStandardPaths::writableLocation(movie ? QStandardPaths::MoviesLocation
                                                       : QStandardPaths::PicturesLocation);
    if (root.isEmpty() || !QDir().mkpath(root + "/Dana"))
        return {};
    return root + "/Dana/" + QDateTime::currentDateTime().toString("yyyy-MM-dd_hh-mm-ss-zzz") + "-" +
           QUuid::createUuid().toString(QUuid::Id128).left(8) + (movie ? ".webm" : ".png");
}

// Keep the preview and OCR input identical. Zoom always uses the original frame.
QImage magnify(const QImage &source, int zoom, int contrast, QPoint center) {
    auto frame = source;
    if (zoom > 100) {
        int w = source.width() * 100 / zoom, h = source.height() * 100 / zoom;
        frame = source.copy(qBound(0, center.x() - w / 2, source.width() - w),
                            qBound(0, center.y() - h / 2, source.height() - h), w, h);
    }
    if (contrast != 100) {
        uchar table[256];
        for (int i = 0; i < 256; ++i)
            table[i] = qBound(0, 128 + (i - 128) * contrast / 100, 255);
        for (int y = 0; y < frame.height(); ++y) {
            auto row = frame.scanLine(y);
            for (int i = 0; i < frame.width() * 3; ++i)
                row[i] = table[row[i]];
        }
    }
    return frame;
}

class Viewfinder final : public QWidget {
    QPointF last;
    QRect bounds() const {
        QRect box(QPoint(), picture.size().scaled(size(), Qt::KeepAspectRatio));
        box.moveCenter(rect().center());
        return box;
    }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        QPainterPath area;
        area.addRoundedRect(rect(), 14, 14);
        p.fillPath(area, QColor("#0b1622"));
        p.setClipPath(area);
        if (!picture.isNull()) {
            p.drawImage(bounds(), picture);
            return;
        }
        p.drawPixmap(width() / 2 - 36, height() / 2 - 64, glyph("Camera", 72).pixmap(72));
        p.setPen(Qt::white);
        p.drawText(rect().translated(0, 36), Qt::AlignCenter, tr2("Camera off", "الكاميرا متوقفة"));
    }
    void mousePressEvent(QMouseEvent *event) override {
        last = event->position();
        setFocus();
    }
    void mouseMoveEvent(QMouseEvent *event) override {
        if (picture.isNull() || !(event->buttons() & Qt::LeftButton))
            return;
        const auto change =
            (last - event->position()) * (double(picture.width()) / qMax(1, bounds().width()));
        last = event->position();
        pan(change.toPoint());
    }
    void keyPressEvent(QKeyEvent *event) override {
        switch (event->key()) {
        case Qt::Key_Left:
            pan({-20, 0});
            break;
        case Qt::Key_Right:
            pan({20, 0});
            break;
        case Qt::Key_Up:
            pan({0, -20});
            break;
        case Qt::Key_Down:
            pan({0, 20});
            break;
        default:
            QWidget::keyPressEvent(event);
        }
    }

  public:
    QImage picture;
    std::function<void(QPoint)> pan;
    Viewfinder() {
        setMinimumSize(320, 165);
        setFocusPolicy(Qt::StrongFocus);
        setAccessibleName(tr2("Camera preview. Use arrows to pan when zoomed.",
                              "معاينة الكاميرا. استخدم الأسهم لتحريك الصورة عند التكبير."));
    }
};

// Only commit a video after the encoder has drained successfully.
class Recorder final : public QObject {
    QProcess encoder;
    QSaveFile file;
    bool ending = false;
    bool failed = false;
    void drain() {
        const auto packet = encoder.readAllStandardOutput();
        if (file.isOpen() && file.write(packet) != packet.size()) {
            failed = true;
            encoder.kill();
        }
    }
    void finish(bool ok) {
        if (!file.isOpen())
            return;
        drain();
        const bool saved = ok && ending && !failed && file.pos() > 0 && file.commit();
        if (file.isOpen()) {
            file.cancelWriting();
            file.commit();
        }
        done(saved);
    }

  public:
    std::function<void(bool)> done;
    Recorder() {
        connect(&encoder, &QProcess::readyReadStandardOutput, this, [this] { drain(); });
        connect(&encoder, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
            finish(!code && status == QProcess::NormalExit);
        });
        connect(&encoder, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
            if (error == QProcess::FailedToStart)
                finish(false);
            else {
                failed = true;
                encoder.kill();
            }
        });
    }
    bool busy() const { return file.isOpen(); }
    bool recording() const { return busy() && !ending; }
    bool start(bool audio = false) {
        file.setFileName(outputPath(true));
        if (file.fileName().isEmpty() || !file.open(QIODevice::WriteOnly))
            return false;
        file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
        failed = ending = false;
        if (audio)
            encoder.start(
                "ffmpeg",
                {"-hide_banner", "-loglevel",   "error",   "-f",         "rawvideo", "-pixel_format",
                 "rgb24",        "-video_size", "960x540", "-framerate", "15",       "-i",
                 "pipe:0",       "-f",          "pulse",   "-i",         "default",  "-map",
                 "0:v",          "-map",        "1:a",     "-c:v",       "libvpx",   "-deadline",
                 "realtime",     "-threads",    "3",       "-c:a",       "libopus",  "-shortest",
                 "-f",           "webm",        "pipe:1"});
        else
            encoder.start("gst-launch-1.0", {"-q",
                                             "fdsrc",
                                             "fd=0",
                                             "!",
                                             "rawvideoparse",
                                             "format=rgb",
                                             "width=960",
                                             "height=540",
                                             "framerate=15/1",
                                             "!",
                                             "videoconvert",
                                             "!",
                                             "vp8enc",
                                             "deadline=1",
                                             "!",
                                             "webmmux",
                                             "streamable=true",
                                             "!",
                                             "fdsink",
                                             "fd=1",
                                             "sync=false"});
        return true;
    }
    void append(const QImage &picture) {
        if (!recording())
            return;
        // Never let a slow encoder accumulate an unbounded queue or speed the movie up.
        if (encoder.bytesToWrite() > frameBytes * 15 ||
            encoder.write(reinterpret_cast<const char *>(picture.constBits()), frameBytes) !=
                frameBytes) {
            failed = true;
            encoder.kill();
        }
    }
    void stop() {
        if (!recording())
            return;
        ending = true;
        encoder.closeWriteChannel();
    }
    void shutdown() {
        stop();
        if (busy() && !encoder.waitForFinished(3000)) {
            encoder.kill();
            encoder.waitForFinished(500);
        }
    }
};

class CameraPane final : public QWidget {
    CameraSources scan;
    QList<CameraSource> sources;
    Viewfinder *view = new Viewfinder;
    QComboBox *device = new QComboBox, *mode = new QComboBox, *filter = new QComboBox,
              *timer = new QComboBox;
    QPushButton *power, *refresh, *freeze, *read, *shutter, *record;
    QWidget *controls = new QWidget, *photos = new QWidget;
    QSlider *zoom = new QSlider(Qt::Horizontal), *contrast = new QSlider(Qt::Horizontal);
    QLabel *status = new QLabel, *factor = new QLabel, *gain = new QLabel;
    QTextEdit *text = new QTextEdit;
    QTimer watchdog, countdown;
    QProcess *stream = nullptr, *reader = nullptr;
    Recorder movie;
    QByteArray pending;
    QImage raw;
    QPoint center{widthPx / 2, heightPx / 2};
    int remaining = 0;

    bool isMagnifier() const { return mode->currentIndex() == 1; }
    void updateControls() {
        const bool ready = !raw.isNull(), busy = movie.busy(), active = stream || ready;
        const bool mag = isMagnifier();
        controls->setVisible(mag);
        photos->setVisible(!mag);
        power->setEnabled(!sources.isEmpty());
        power->setText(!stream && ready ? tr2("Clear image", "مسح اللقطة")
                       : active         ? tr2("Close camera", "إغلاق الكاميرا")
                                        : tr2("Start camera", "تشغيل الكاميرا"));
        refresh->setEnabled(!active);
        device->setEnabled(!active);
        mode->setEnabled(!busy && !remaining);
        freeze->setEnabled(ready);
        freeze->setText(!stream && ready ? tr2("Resume", "استئناف") : tr2("Freeze", "تجميد اللقطة"));
        read->setEnabled(ready);
        read->setText(reader ? tr2("Stop reading", "إيقاف القراءة")
                             : tr2("Read aloud", "قراءة بصوت عالٍ"));
        zoom->setEnabled(ready);
        contrast->setEnabled(ready);
        filter->setEnabled(!busy && !remaining);
        timer->setEnabled(!busy && !remaining);
        shutter->setEnabled(ready && stream && !busy);
        shutter->setText(remaining ? tr2("Cancel", "إلغاء") : tr2("Take photo", "التقاط صورة"));
        record->setEnabled(stream && ready && !remaining && (!busy || movie.recording()));
        record->setText(movie.recording() ? tr2("Stop recording", "إيقاف التسجيل")
                                          : tr2("Silent video", "فيديو صامت"));
        for (auto button : {read, freeze, power, record, shutter})
            button->setMinimumWidth(button->fontMetrics().horizontalAdvance(button->text()) + 40);
    }

    void reload() {
        if (stream || !raw.isNull())
            return;
        sources = scan();
        device->clear();
        for (const auto &source : sources)
            device->addItem(source.name);
        if (sources.isEmpty())
            device->addItem(tr2("No camera", "لا توجد كاميرا"));
        status->setText(sources.isEmpty() ? tr2("Connect a camera and refresh the list.",
                                                "وصّل كاميرا ثم حدّث القائمة.")
                                          : tr2("Choose a camera, then start it when ready.",
                                                "اختر الكاميرا وشغّلها متى ما كنت جاهزًا."));
        updateControls();
    }
    void draw() {
        auto &picture = view->picture;
        picture = raw;
        if (!raw.isNull()) {
            if (isMagnifier()) {
                auto hx = widthPx * 50 / zoom->value(), hy = heightPx * 50 / zoom->value();
                center = {qBound(hx, center.x(), widthPx - hx), qBound(hy, center.y(), heightPx - hy)};
                picture = magnify(raw, zoom->value(), contrast->value(), center);
            } else if (filter->currentIndex() == 1) {
                picture = raw.convertToFormat(QImage::Format_Grayscale8)
                              .convertToFormat(QImage::Format_RGB888);
            } else if (filter->currentIndex() == 2)
                picture.invertPixels();
        }
        factor->setText(QString::number(zoom->value() / 100., 'f', 1) + QStringLiteral("×"));
        gain->setText(QString::number(contrast->value()) + "%");
        view->setCursor(isMagnifier() && zoom->value() > 100 ? Qt::OpenHandCursor : Qt::ArrowCursor);
        view->update();
    }
    void stopProcess(QProcess *&child) {
        if (!child)
            return;
        auto p = std::exchange(child, nullptr);
        p->disconnect();
        if (p->state() != QProcess::NotRunning) {
            p->kill();
            p->waitForFinished(500);
        }
        p->deleteLater();
    }
    void stopReading() {
        stopProcess(reader);
        text->clear();
        text->hide();
    }
    void pause() {
        watchdog.stop();
        stopProcess(stream);
        pending.clear();
        countdown.stop();
        remaining = 0;
        movie.stop();
        status->setText(tr2("Image frozen. The camera is off.", "اللقطة مجمّدة والكاميرا متوقفة."));
        updateControls();
    }
    void closeCamera() {
        stopReading();
        pause();
        raw = {};
        center = {widthPx / 2, heightPx / 2};
        draw();
        status->setText(tr2("Camera off", "الكاميرا متوقفة"));
        updateControls();
    }
    void failed() {
        closeCamera();
        status->setText(tr2("Camera unavailable. Check permissions or choose another device.",
                            "تعذّر تشغيل الكاميرا. تحقق من الأذونات أو اختر جهازًا آخر."));
    }
    void receive() {
        pending += stream->readAllStandardOutput();
        while (pending.size() >= frameBytes) {
            auto first = raw.isNull();
            raw = QImage(reinterpret_cast<const uchar *>(pending.constData()), widthPx, heightPx,
                         QImage::Format_RGB888)
                      .copy();
            pending.remove(0, frameBytes);
            draw();
            if (movie.recording())
                movie.append(view->picture);
            if (first) {
                status->setText(tr2("Camera on", "الكاميرا تعمل"));
                updateControls();
            }
            watchdog.start();
        }
    }
    void start() {
        int i = device->currentIndex();
        if (stream || i < 0 || i >= sources.size())
            return;
        stopReading();
        raw = {};
        draw();
        stream = new QProcess(this);
        stream->setStandardErrorFile(QProcess::nullDevice());
        connect(stream, &QProcess::readyReadStandardOutput, this, [this] { receive(); });
        connect(stream, &QProcess::finished, this, [this] { failed(); });
        connect(stream, &QProcess::errorOccurred, this, [this](auto e) {
            if (e == QProcess::FailedToStart)
                failed();
        });
        status->setText(tr2("Starting camera…", "جارٍ تشغيل الكاميرا…"));
        updateControls();
        watchdog.start();
        auto pipeline = QStringList{"-q"} + sources.at(i).pipeline;
        pipeline << "!" << "videoconvert" << "!" << "videoscale" << "add-borders=true"
                 << "!" << "videorate" << "!"
                 << "video/x-raw,format=RGB,width=960,height=540,framerate=15/1"
                 << "!" << "fdsink" << "fd=1" << "sync=false";
        stream->start("gst-launch-1.0", pipeline);
    }
    void readLocal(bool speech, const QByteArray &input) {
        auto p = reader = new QProcess(this);
        auto env = QProcessEnvironment::systemEnvironment();
        env.insert("OMP_THREAD_LIMIT", "2");
        env.insert("LC_ALL", "C.UTF-8");
        p->setProcessEnvironment(env);
        auto finish = [this, p, speech](bool ok) {
            auto words = QString::fromUtf8(p->readAllStandardOutput()).trimmed();
            stopProcess(reader);
            if (!ok)
                status->setText(speech ? tr2("Could not play speech.", "تعذّر تشغيل النطق.")
                                       : tr2("Could not read the image.", "تعذّر التعرف على النص."));
            else if (speech)
                status->setText(tr2("Finished reading.", "اكتملت القراءة."));
            else if (words.isEmpty())
                status->setText(
                    tr2("No text found. Try adjusting contrast.", "لم يظهر نص. جرّب تعديل التباين."));
            else {
                text->setPlainText(words);
                text->setLayoutDirection(words.isRightToLeft() ? Qt::RightToLeft : Qt::LeftToRight);
                text->selectAll();
                text->setAlignment(words.isRightToLeft() ? Qt::AlignRight : Qt::AlignLeft);
                text->moveCursor(QTextCursor::Start);
                text->show();
                readLocal(true, words.toUtf8());
            }
            updateControls();
        };
        connect(p, &QProcess::finished, this, [finish](int code, QProcess::ExitStatus how) {
            finish(!code && how == QProcess::NormalExit);
        });
        connect(p, &QProcess::errorOccurred, this, [finish](auto error) {
            if (error == QProcess::FailedToStart)
                finish(false);
        });
        QTimer::singleShot(speech ? 300000 : 30000, p, [p] {
            if (p->state() != QProcess::NotRunning)
                p->kill();
        });
        if (speech) {
            int balance = 0;
            for (auto c : QString::fromUtf8(input))
                balance +=
                    int(c.script() == QChar::Script_Arabic) - int(c.script() == QChar::Script_Latin);
            status->setText(tr2("Reading aloud…", "جارٍ النطق…"));
            p->start("espeak-ng", {"--stdin", "-v", balance > 0 ? "ar" : "en"});
        } else {
            status->setText(
                tr2("Recognizing text on this device…", "جارٍ التعرّف على النص على هذا الجهاز…"));
            p->start("tesseract", {"stdin", "stdout", "-l", "ara+eng", "--psm", "6"});
        }
        p->write(input);
        p->closeWriteChannel();
        updateControls();
    }
    void toggleReader() {
        if (reader) {
            stopProcess(reader);
            status->setText(tr2("Reading stopped.", "توقفت القراءة."));
            updateControls();
            return;
        }
        if (!prefs().value("liveText", true).toBool()) {
            status->setText(
                tr2("Enable Live Text in Language & Region.", "فعّل النص الحي في اللغة والمنطقة."));
            return;
        }
        pause();
        stopReading();
        QBuffer png;
        png.open(QIODevice::WriteOnly);
        if (view->picture.save(&png, "PNG"))
            readLocal(false, png.data());
    }

    void capture() {
        if (!remaining || !stream || raw.isNull())
            return;
        QSaveFile file(outputPath(false));
        bool ok = !file.fileName().isEmpty() && file.open(QIODevice::WriteOnly);
        if (ok) {
            file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
            ok = view->picture.save(&file, "PNG") && file.commit();
        }
        if (!ok)
            remaining = 0;
        else if (--remaining)
            countdown.start(450);
        status->setText(ok ? tr2("Saved in Pictures/Dana", "حُفظت اللقطة في مجلد دانة داخل الصور")
                           : tr2("Could not save photo.", "تعذّر حفظ الصورة."));
        updateControls();
    }
    void take() {
        if (remaining) {
            remaining = 0;
            countdown.stop();
            status->setText(tr2("Cancelled", "أُلغي التصوير"));
        } else {
            auto delay = timer->currentData().toInt();
            remaining = delay < 0 ? 3 : 1;
            if (delay > 0) {
                countdown.start(delay * 1000);
                status->setText(tr2("Photo in %1 seconds…", "التصوير بعد %1 ثوانٍ…").arg(delay));
            } else
                capture();
        }
        updateControls();
    }

  public:
    CameraPane(bool magnifier, CameraSources lookup) : scan(std::move(lookup)) {
        auto body = new QVBoxLayout(this);
        body->setContentsMargins(18, 4, 18, 14);
        body->setSpacing(10);
        auto addButton = [this](QBoxLayout *row, QString id, QString title, auto fn) {
            auto button = new QPushButton(title);
            button->setObjectName(id);
            button->setMinimumHeight(36);
            connect(button, &QPushButton::clicked, this, fn);
            row->addWidget(button);
            return button;
        };
        auto bar = new QHBoxLayout;
        mode->setObjectName("mode");
        mode->setAccessibleName(tr2("Mode", "الوضع"));
        mode->addItems({tr2("Camera", "الكاميرا"), tr2("Magnifier", "المكبّر")});
        mode->setCurrentIndex(magnifier ? 1 : 0);
        device->setAccessibleName(tr2("Camera device", "جهاز الكاميرا"));
        device->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        device->setMinimumContentsLength(9);
        bar->addWidget(mode);
        bar->addStretch();
        bar->addWidget(device, 2);
        refresh = addButton(bar, "refresh", tr2("Refresh", "تحديث"), [this] { reload(); });
        power = addButton(bar, "power", "", [this] {
            if (stream || !raw.isNull())
                closeCamera();
            else
                start();
        });
        body->addLayout(bar);
        body->addWidget(view, 1);
        text->setReadOnly(true);
        text->setAcceptRichText(false);
        text->setObjectName("recognizedText");
        text->setAccessibleName(tr2("Recognized text", "النص المقروء"));
        text->setFixedHeight(72);
        text->setStyleSheet("QTextEdit{font-size:18px;padding:6px;border-radius:10px;background:"
                            "rgba(120,130,150,24);}");
        text->hide();
        body->addWidget(text);
        auto box = new QVBoxLayout(controls);
        box->setContentsMargins(0, 0, 0, 0);
        auto sliders = new QHBoxLayout;
        auto addSlider = [&](QSlider *slider, QString id, QString title, QLabel *label, int low,
                             int high) {
            slider->setObjectName(id);
            slider->setAccessibleName(title);
            slider->setRange(low, high);
            slider->setSingleStep(10);
            slider->setPageStep(50);
            slider->setValue(100);
            sliders->addWidget(new QLabel(title));
            sliders->addWidget(slider, 1);
            label->setMinimumWidth(48);
            sliders->addWidget(label);
            connect(slider, &QSlider::valueChanged, this, [this] { adjust(); });
        };
        addSlider(zoom, "zoom", tr2("Magnification", "التكبير"), factor, 100, 800);
        sliders->addSpacing(24);
        addSlider(contrast, "contrast", tr2("Contrast", "التباين"), gain, 50, 300);
        box->addLayout(sliders);
        auto actions = new QHBoxLayout;
        addButton(actions, "reset", tr2("Reset", "إعادة ضبط"), [this] {
            zoom->setValue(100);
            contrast->setValue(100);
        });
        actions->addStretch();
        freeze = addButton(actions, "freeze", "", [this] {
            if (stream)
                pause();
            else
                start();
        });
        read = addButton(actions, "read", "", [this] { toggleReader(); });
        read->setDefault(true);
        addButton(actions, "copy-text", tr2("Copy text", "نسخ النص"), [this] {
            if (!text->toPlainText().isEmpty())
                QApplication::clipboard()->setText(text->toPlainText());
        });
        box->addLayout(actions);
        body->addWidget(controls);
        auto row = new QHBoxLayout(photos);
        row->setContentsMargins(0, 0, 0, 0);
        filter->setObjectName("filter");
        filter->setAccessibleName(tr2("Effect", "المؤثر"));
        filter->addItems({tr2("Natural", "طبيعي"), tr2("Monochrome", "أبيض وأسود"),
                          tr2("Negative", "ألوان معكوسة")});
        timer->setObjectName("timer");
        timer->setAccessibleName(tr2("Shutter mode", "وضع الالتقاط"));
        timer->addItem(tr2("Single", "صورة واحدة"), 0);
        timer->addItem(tr2("3 seconds", "٣ ثوانٍ"), 3);
        timer->addItem(tr2("10 seconds", "١٠ ثوانٍ"), 10);
        timer->addItem(tr2("Burst of 3", "٣ صور متتابعة"), -1);
        row->addWidget(filter);
        row->addWidget(timer);
        row->addStretch();
        auto audio = new QCheckBox(tr2("Microphone", "الميكروفون"));
        audio->setObjectName("microphone");
        row->addWidget(audio);
        record = addButton(row, "record", "", [this, audio] {
            if (movie.recording()) {
                movie.stop();
                status->setText(tr2("Saving video…", "جارٍ حفظ الفيديو…"));
            } else if (movie.start(audio->isChecked())) {
                audio->setEnabled(false);
                status->setText(audio->isChecked()
                                    ? tr2("Recording video and sound…", "جارٍ تسجيل الفيديو والصوت…")
                                    : tr2("Recording without audio…", "جارٍ التسجيل بدون صوت…"));
            } else
                status->setText(tr2("Cannot record video.", "تعذّر التسجيل."));
            updateControls();
        });
        shutter = addButton(row, "shutter", "", [this] { take(); });
        shutter->setDefault(true);
        body->addWidget(photos);
        status->setObjectName("status");
        status->setAlignment(Qt::AlignCenter);
        status->setWordWrap(true);
        body->addWidget(status);
        movie.done = [this, audio](bool ok) {
            audio->setEnabled(true);
            status->setText(ok ? tr2("Saved in Videos/Dana", "حُفظ المقطع في مجلد دانة داخل الفيديو")
                               : tr2("Could not save the recording.", "تعذّر حفظ التسجيل."));
            updateControls();
        };
        connect(filter, &QComboBox::currentIndexChanged, this, [this] { draw(); });
        connect(mode, &QComboBox::currentIndexChanged, this, [this] {
            if (!stream && !raw.isNull())
                closeCamera();
            else
                stopReading();
            draw();
            updateControls();
        });
        view->pan = [this](QPoint step) {
            if (!isMagnifier() || zoom->value() == 100 || raw.isNull())
                return;
            center += step;
            adjust();
        };
        watchdog.setInterval(10000);
        watchdog.setSingleShot(true);
        connect(&watchdog, &QTimer::timeout, this, [this] { failed(); });
        countdown.setSingleShot(true);
        connect(&countdown, &QTimer::timeout, this, [this] { capture(); });
        draw();
        reload();
    }
    void adjust() {
        if (reader || !text->isHidden()) {
            stopReading();
            status->setText(tr2("Image frozen.", "اللقطة مجمّدة."));
            updateControls();
        }
        draw();
    }
    ~CameraPane() override {
        closeCamera();
        movie.shutdown();
    }
};
} // namespace

Frame *camera(bool magnifier, CameraSources sources) {
    auto window = new Frame(tr2("Dana Camera", "كاميرا دانة"), 890, 690);
    window->setWindowIcon(glyph("Camera"));
    window->body->addWidget(
        new CameraPane(magnifier, sources ? std::move(sources) : CameraSources(devices)), 1);
    return window;
}
} // namespace DK
