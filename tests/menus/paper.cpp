// Standalone Qt Widgets client. Only Qt publishes its menu.
#include <QtWidgets>
int main(int argc, char **argv) {
    QApplication app(argc, argv);
    app.setApplicationName("Paper");
    app.setDesktopFileName("org.example.Paper");
    QMainWindow window;
    window.setWindowTitle("Paper");
    auto page = new QTextEdit;
    page->setStyleSheet("background:white;color:#1e2b39;padding:36px;border:0;font:16px 'Noto Sans';");
    page->setHtml("<h1>Field notes</h1><p>Morning light on the dunes.</p>");
    window.setCentralWidget(page);
    auto bar = window.menuBar();
    auto file = bar->addMenu("&File");
    auto projects = file->addMenu("&Open Recent");
    projects->addAction("Coastline", page, [page] {
        page->setHtml("<h1>Coastline</h1><p>Waves breaking along the shore.</p>");
        qInfo("PAPER_RECENT_OPENED");
    });
    projects->addAction("Desert", page, [page] { page->setPlainText("Desert"); });
    file->addSeparator();
    file->addAction("&New", QKeySequence::New, page, &QTextEdit::clear);
    file->addAction("Save As…")->setEnabled(false);
    file->addSeparator();
    file->addAction("Close", QKeySequence::Close, &window, &QMainWindow::close);
    auto edit = bar->addMenu("&Edit");
    edit->addAction("&Copy", QKeySequence::Copy, page, &QTextEdit::copy);
    edit->addAction("&Paste", QKeySequence::Paste, page, &QTextEdit::paste);
    edit->addAction("Select All", QKeySequence::SelectAll, page, &QTextEdit::selectAll);
    auto view = bar->addMenu("&View");
    auto wrap = view->addAction("Wrap Text");
    wrap->setCheckable(true);
    wrap->setChecked(true);
    QObject::connect(wrap, &QAction::toggled, page, [page](bool on) {
        page->setLineWrapMode(on ? QTextEdit::WidgetWidth : QTextEdit::NoWrap);
        qInfo("PAPER_WRAP %d", on);
    });
    window.resize(650, 414);
    window.show();
    qInfo("Paper on %s native=%d", qPrintable(app.platformName()), bar->isNativeMenuBar());
    return app.exec();
}
