// Started only from tests/wayfire-lock against its private Wayland and D-Bus sockets.
#include "native.hpp"
#include <QtTest>
int main(int argc, char **argv) {
    const auto dir = QDir::currentPath();
    if (qEnvironmentVariable("XDG_RUNTIME_DIR") != dir || !dir.contains("/.work/lock.") ||
        qEnvironmentVariable("WAYLAND_DISPLAY") != "wayland-1" ||
        qEnvironmentVariable("WLR_BACKENDS") != "headless" ||
        qEnvironmentVariable("HOME") != dir + "/home")
        return 2;
    QApplication app(argc, argv);
    DK::installThemeWatch();
    if (app.platformName() != "wayland")
        return 2;
    std::unique_ptr<DK::Frame> w(DK::utility(Dana::Tool::Capture, {}));
    w->show();
    w->findChild<QSpinBox *>()->setValue(0);
    auto stop = w->findChild<QPushButton *>("stopRecording");
    auto options = w->findChild<QComboBox *>();
    options->setCurrentText("HEADLESS-2");
    auto files = [](auto kind, QString pattern) {
        QDir path(QStandardPaths::writableLocation(kind));
        for (auto f : path.entryInfoList({pattern}, QDir::Files))
            if (f.size() > 1024)
                return true;
        return false;
    };
    QComboBox *target = nullptr;
    for (auto list : w->findChildren<QComboBox *>()) {
        const auto title = DK::rtl() ? "الملاحظات" : "org.danaos.Notes";
        int i = list->findText(QString::fromUtf8(title) + "  #", Qt::MatchStartsWith);
        if (i >= 0) {
            target = list;
            target->setCurrentIndex(i);
        }
    }
    if (!target || target->currentData().toInt() <= 0)
        return 8;
    w->findChild<QPushButton *>("still")->click();
    if (!QTest::qWaitFor(
            [&] { return w->isVisible() && files(QStandardPaths::PicturesLocation, "*.png"); }, 4000))
        return 3;
    QDir shots(QStandardPaths::writableLocation(QStandardPaths::PicturesLocation));
    auto images = shots.entryInfoList({"*.png"}, QDir::Files);
    if (images.size() != 1 || QImageReader(images.first().absoluteFilePath()).size() != QSize(680, 520))
        return 9;
    target->setCurrentIndex(0);
    w->findChild<QPushButton *>("video")->click();
    if (!QTest::qWaitFor([&] { return stop->isVisible(); }, 4000))
        return 4;
    QFile marker("recording-started");
    if (!marker.open(QIODevice::WriteOnly))
        return 5;
    marker.close();
    if (!QTest::qWaitFor([&] { return !stop->isVisible(); }, 7000))
        return 6;
    for (auto text : w->findChildren<QLabel *>())
        if (text->text().endsWith(".webm") && files(QStandardPaths::MoviesLocation, "*.webm"))
            return 0;
    return 7;
}
