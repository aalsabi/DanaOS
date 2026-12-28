#include "camera.hpp"
#include <QtTest>
#include <cstdio>

#define CHECK(condition)                                                                               \
    do {                                                                                               \
        if (!(condition)) {                                                                            \
            qCritical() << "Camera test failed at" << __LINE__ << #condition;                          \
            return 1;                                                                                  \
        }                                                                                              \
    } while (false)

static bool executable(const QString &path, const QByteArray &script) {
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write("#!/bin/sh\n" + script) > 0 &&
           file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner |
                               QFileDevice::ExeOwner);
}

// The default test has no camera or multimedia prerequisites. In integration
// mode the actual capture, video encoder, OCR and speech engines run headlessly.
int main(int argc, char **argv) {
    QTemporaryDir home;
    CHECK(home.isValid());
    auto dir = home.path();
    for (const char *key : {"HOME", "XDG_CONFIG_HOME", "XDG_CACHE_HOME", "XDG_DATA_HOME"})
        qputenv(key, dir.toUtf8());
    QApplication app(argc, argv);
    app.setDesktopFileName("org.danaos.Camera");
    auto real = qEnvironmentVariableIntValue("DANA_CAMERA_INTEGRATION") == 1;
    const auto espeak = QStandardPaths::findExecutable("espeak-ng");
    if (real) {
        CHECK(!espeak.isEmpty());
        qputenv("SPEAK_BIN", espeak.toUtf8());
        CHECK(executable(dir + "/espeak-ng", R"(exec "$SPEAK_BIN" -w "$HOME/speech.wav" "$@"
)"));
    } else {
        CHECK(executable(dir + "/gst-launch-1.0", R"(cat "$HOME/frame"
exec sleep 15
)"));
        CHECK(executable(dir + "/tesseract", R"(cat > "$HOME/read.png"
echo 'Dana Test'
)"));
        CHECK(executable(dir + "/espeak-ng", R"(cat > "$HOME/spoken"
)"));
    }
    qputenv("PATH", dir.toUtf8() + ":" + qgetenv("PATH"));
    DK::prefs().setValue("arabic", true);
    DK::applyTheme();
    CHECK(DK::rtl());
    int scanned = 0;
    auto fixture = dir + "/page.png";
    auto makePage = [&](QString title) {
        QImage page(960, 540, QImage::Format_RGB888);
        page.fill(QColor("#f5f2e8"));
        QPainter p(&page);
        QFont font("DejaVu Sans");
        font.setPixelSize(64);
        p.setFont(font);
        p.setPen(QColor("#273953"));
        p.drawText(page.rect(), Qt::AlignCenter, title);
        p.end();
        QFile frame(dir + "/frame");
        return page.save(fixture) && frame.open(QIODevice::WriteOnly) &&
               frame.write(reinterpret_cast<const char *>(page.constBits()), page.sizeInBytes()) ==
                   page.sizeInBytes();
    };
    CHECK(makePage("Dana Test"));
    auto source = [&]() {
        if (++scanned == 1)
            return QList<DK::CameraSource>{};
        return QList<DK::CameraSource>{
            {"Dana Test",
             {"filesrc", "location=" + fixture, "!", "pngdec", "!", "imagefreeze", "is-live=true"}}};
    };
    std::unique_ptr<DK::Frame> window(DK::camera(true, source));
    auto w = window.get();
    w->show();
    auto button = [w](const char *id) { return w->findChild<QPushButton *>(id); };
    auto power = button("power"), freeze = button("freeze"), read = button("read");
    auto recognized = w->findChild<QTextEdit *>("recognizedText");
    auto mode = w->findChild<QComboBox *>("mode");
    auto zoom = w->findChild<QSlider *>("zoom"), contrast = w->findChild<QSlider *>("contrast");
    auto status = w->findChild<QLabel *>("status");
    CHECK(mode->currentIndex() == 1 && !power->isEnabled() && !read->isEnabled());
    button("refresh")->click();
    CHECK(power->isEnabled() && !freeze->isEnabled() && w->findChildren<QProcess *>().isEmpty());
    power->click();
    CHECK(QTest::qWaitFor([=] { return freeze->isEnabled(); }, 7000));
    auto live = w->grab().toImage();
    zoom->setValue(200);
    contrast->setValue(145);
    CHECK(live != w->grab().toImage());
    freeze->click();
    CHECK(QTest::qWaitFor([=] { return w->findChildren<QProcess *>().isEmpty(); }));
    CHECK(freeze->isEnabled() && read->isEnabled());
    DK::prefs().setValue("liveText", false);
    read->click();
    CHECK(w->findChildren<QProcess *>().isEmpty() && !recognized->isVisible());
    DK::prefs().setValue("liveText", true);
    read->click();
    auto completed = [=] { return recognized->isVisible() && w->findChildren<QProcess *>().isEmpty(); };
    CHECK(QTest::qWaitFor(completed, 15000));
    qInfo() << recognized->toPlainText() << status->text();
    CHECK(recognized->toPlainText().contains("Dana", Qt::CaseInsensitive));
    if (!real) {
        CHECK(QImage(dir + "/read.png").size() == QSize(480, 270));
        CHECK(QImage(dir + "/read.png").pixelColor(0, 0) == QColor("white"));
        QFile spoken(dir + "/spoken");
        CHECK(spoken.open(QIODevice::ReadOnly) && spoken.readAll() == "Dana Test");
    } else {
        CHECK(QFileInfo(dir + "/speech.wav").size() > 1000);
        CHECK(QFile::rename(dir + "/speech.wav", dir + "/english.wav"));
        CHECK(makePage("مرحبا بكم"));
        freeze->click();
        CHECK(QTest::qWaitFor([=] { return read->isEnabled(); }, 7000));
        read->click();
        CHECK(QTest::qWaitFor(completed, 15000));
        qInfo() << recognized->toPlainText() << status->text();
        CHECK(recognized->toPlainText().contains("مرحبا"));
        CHECK(recognized->alignment().testFlag(Qt::AlignRight));
        CHECK(QFileInfo(dir + "/speech.wav").size() > 1000);
        auto screenshot = qEnvironmentVariable("DANA_CAMERA_SHOT");
        if (!screenshot.isEmpty())
            CHECK(w->grab().save(screenshot));
    }
    button("reset")->click();
    CHECK(zoom->value() == 100 && contrast->value() == 100 && !recognized->isVisible());
    power->click();
    CHECK(!read->isEnabled() && !freeze->isEnabled());
    mode->setCurrentIndex(0);
    power->click();
    auto shutter = button("shutter");
    CHECK(QTest::qWaitFor([=] { return shutter->isEnabled(); }, 7000));
    auto timer = w->findChild<QComboBox *>("timer");
    auto album = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation) + "/Dana";
    CHECK(album.startsWith(dir + "/"));
    timer->setCurrentIndex(1);
    shutter->click();
    CHECK(!mode->isEnabled());
    shutter->click();
    CHECK(mode->isEnabled() && !QDir(album).exists());
    timer->setCurrentIndex(3);
    w->findChild<QComboBox *>("filter")->setCurrentIndex(1);
    shutter->click();
    CHECK(QTest::qWaitFor([&] { return QDir(album).entryList({"*.png"}, QDir::Files).size() == 3; },
                          4000));
    auto file = QDir(album).entryInfoList({"*.png"}, QDir::Files).first();
    QImage photo(file.absoluteFilePath());
    CHECK(photo.size() == QSize(960, 540) && photo.allGray());
    if (real) {
        auto record = button("record");
        CHECK(record->isEnabled());
        record->click();
        // Keep both video pipes serviced continuously during recording.
        QEventLoop loop;
        QTimer::singleShot(2500, &loop, &QEventLoop::quit);
        loop.exec();
        CHECK(!mode->isEnabled());
        record->click();
        CHECK(QTest::qWaitFor([=] { return mode->isEnabled(); }, 6000));
        QDir videos(QStandardPaths::writableLocation(QStandardPaths::MoviesLocation) + "/Dana");
        CHECK(videos.path().startsWith(dir + "/"));
        CHECK(videos.entryList({"*.webm"}, QDir::Files).size() == 1);
        auto clip = videos.entryInfoList({"*.webm"}, QDir::Files).first();
        CHECK(clip.size() > 1000);
        CHECK(
            QProcess::execute("gst-launch-1.0", {"-q", "filesrc", "location=" + clip.absoluteFilePath(),
                                                 "!", "decodebin", "!", "fakesink"}) == 0);
    }
    power->click();
    CHECK(!shutter->isEnabled());
    DK::prefs().setValue("arabic", false);
    DK::applyTheme();
    std::unique_ptr<DK::Frame> shortcut(DK::utility(Dana::Tool::Camera, "--magnifier"));
    CHECK(shortcut->findChild<QComboBox *>("mode")->currentText() == "Magnifier");
    CHECK(shortcut->findChildren<QProcess *>().isEmpty());
    qInfo() << "Camera tests passed. Integrated engines:" << real;
    return 0;
}
