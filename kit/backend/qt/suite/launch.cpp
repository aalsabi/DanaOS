#include "launch.hpp"
#include "suite.hpp"
#include <sys/stat.h>
namespace Suite {
Window::~Window() {
    // Process termination can emit finished synchronously. Stop callbacks while
    // the controls they reference still exist, including terminal close events.
    for (auto child : findChildren<QObject *>())
        QObject::disconnect(child, nullptr, this, nullptr);
    for (auto process : findChildren<QProcess *>(QString(), Qt::FindDirectChildrenOnly)) {
        if (process->state() == QProcess::NotRunning)
            continue;
        process->kill();
        process->waitForFinished(1000);
    }
}
Window::Window(QString key, QString title, QString arg)
    : Frame(title, 940, 650), id(key), fileArg(arg) {
    setObjectName("dana-" + id);
    setWindowIcon(QIcon::fromTheme("org.danaos." + key));
    area = new QVBoxLayout;
    area->setContentsMargins(19, 4, 19, 6);
    area->setSpacing(11);
    body->addLayout(area, 1);
    state = label("");
    state->setAlignment(Qt::AlignCenter);
    state->setMinimumHeight(28);
    body->addWidget(state);
    setStyleSheet(
        "QListWidget,QTextEdit,QPlainTextEdit,QTreeWidget,QTableWidget {border:1px solid "
        "rgba(120,140,160,45); border-radius:12px;padding:6px;} QListWidget::item "
        "{padding:6px;border-radius:7px;} QListWidget::item:selected{background:#237ad8;color:white;} "
        "QProgressBar{min-height:15px;}");
}
void Window::run(QString cmd, QStringList args, Result success, QByteArray input, int timeout) {
    auto p = new QProcess(this);
    p->setWorkingDirectory(QDir::homePath());
    showStatus(T("Working…", "جارٍ التنفيذ…"));
    connect(p, &QProcess::errorOccurred, this, [=, this](auto error) {
        if (error == QProcess::FailedToStart) {
            showStatus(T("Unavailable · ", "غير متاح · ") + cmd);
            p->deleteLater();
        }
    });
    connect(p, &QProcess::finished, this, [=, this](int code, QProcess::ExitStatus st) {
        auto data = QString::fromUtf8(p->readAllStandardOutput()).trimmed();
        auto error = QString::fromUtf8(p->readAllStandardError()).trimmed();
        p->deleteLater();
        if (code || st != QProcess::NormalExit) {
            showStatus(T("Could not complete · ", "تعذّر التنفيذ · ") +
                       (error.isEmpty() ? data : error).right(400));
            return;
        }
        showStatus(T("Done", "تم"));
        if (success)
            success(data);
        else if (!data.isEmpty())
            showStatus(data);
    });
    QTimer::singleShot(timeout, p, [p] {
        if (p->state() != QProcess::NotRunning)
            p->kill();
    });
    p->start(cmd, args);
    if (!input.isEmpty())
        p->write(input);
    p->closeWriteChannel();
}
} // namespace Suite
int Dana::launchSuite(int argc, char **argv) {
    umask(0077);
    QApplication app(argc, argv);
    auto key = app.arguments().value(1);
    app.setApplicationName("dana-suite");
    if (key == "translate-ui") {
        DK::installThemeWatch();
        app.setDesktopFileName("org.danaos.TranslateUI");
        Suite::Window w(key, DK::tr2("Interface translator", "ترجمة واجهات البرامج"), {});
        w.area->addWidget(
            DK::label(DK::tr2("Select a part of another window. Text is read and translated locally.",
                              "حدّد جزءًا من نافذة برنامج آخر. تتم القراءة والترجمة محليًا على جهازك.")));
        auto bar = w.row();
        auto translations = new QTableWidget(0, 2);
        translations->setHorizontalHeaderLabels({"English", "العربية"});
        translations->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
        translations->setEditTriggers(QAbstractItemView::NoEditTriggers);
        translations->verticalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
        w.area->addWidget(translations, 1);
        auto convert = [&](QString input) {
            QStringList lines = input.split('\n', Qt::SkipEmptyParts);
            if (lines.isEmpty()) {
                w.showStatus(DK::tr2("No text detected", "لم يتم التعرف على نص"));
                return;
            }
            translations->setRowCount(0);
            for (auto line : lines.mid(0, 60)) {
                auto s = line.simplified().left(250);
                if (s.isEmpty())
                    continue;
                auto n = translations->rowCount();
                translations->insertRow(n);
                translations->setItem(n, 0, new QTableWidgetItem(s));
                translations->setItem(n, 1, new QTableWidgetItem("…"));
            }
            auto src = std::make_shared<QStringList>();
            for (int i = 0; i < translations->rowCount(); i++)
                src->append(translations->item(i, 0)->text());
            if (!src->isEmpty())
                w.task(
                    {"ui-translate"},
                    [=](QString data) {
                        auto rows = QJsonDocument::fromJson(data.toUtf8()).array();
                        for (int i = 0; i < qMin(translations->rowCount(), int(rows.size())); i++)
                            if (translations->item(i, 0)->text() == src->value(i))
                                translations->item(i, 1)->setText(rows.at(i).toString());
                    },
                    QJsonDocument(QJsonArray::fromStringList(*src)).toJson(), 120000);
        };
        w.action(bar, DK::tr2("Select screen area", "تحديد جزء من الشاشة"), [&] {
            if (!DK::prefs().value("liveText", true).toBool()) {
                w.showStatus(DK::tr2("Enable Live Text first", "فعّل النص الحي أولًا"));
                return;
            }
            w.hide();
            QTimer::singleShot(350, &w, [&] {
                auto select = new QProcess(&w);
                select->setProgram("slurp");
                QObject::connect(select, &QProcess::errorOccurred, &w, [&] { w.show(); });
                QObject::connect(select, &QProcess::finished, &w, [&, select](int exitCode) {
                    auto rect = QString::fromUtf8(select->readAllStandardOutput()).trimmed();
                    select->deleteLater();
                    if (exitCode || rect.isEmpty()) {
                        w.show();
                        return;
                    }
                    auto capture = new QProcess(&w);
                    QObject::connect(capture, &QProcess::errorOccurred, &w, [&] { w.show(); });
                    QObject::connect(capture, &QProcess::finished, &w, [&, capture](int code) {
                        w.show();
                        capture->deleteLater();
                        if (!code)
                            w.run("tesseract", {"stdin", "stdout", "-l", "eng", "--psm", "6"}, convert,
                                  capture->readAllStandardOutput());
                    });
                    capture->start("grim", {"-g", rect, "-"});
                });
                select->start();
            });
        });
        w.action(bar, DK::tr2("Paste labels", "لصق نصوص القوائم"),
                 [&] { convert(app.clipboard()->text()); });
        w.action(bar, DK::tr2("Copy Arabic", "نسخ الترجمة"), [&] {
            QStringList items;
            for (int i = 0; i < translations->rowCount(); i++)
                items << translations->item(i, 1)->text();
            app.clipboard()->setText(items.join('\n'));
        });
        w.show();
        return app.exec();
    }
    if (key == "annotate") {
        DK::installThemeWatch();
        Suite::Window pane(key, DK::tr2("Markup", "رسم وتوقيع"), app.arguments().value(2));
        pane.documents();
        pane.show();
        return app.exec();
    }
    if (key == "--alarms") {
        QLockFile lock(Suite::storage() + "/alarms.lock");
        if (!lock.tryLock())
            return 0;
        QTimer t;
        QObject::connect(&t, &QTimer::timeout, Suite::checkAlarms);
        t.start(10000);
        Suite::checkAlarms();
        return app.exec();
    }
    QFile entries(QCoreApplication::applicationDirPath() + "/../share/danaos/entries.tsv");
    if (!entries.open(QIODevice::ReadOnly))
        return 2;
    while (!entries.atEnd()) {
        auto entry = QString::fromUtf8(entries.readLine()).trimmed().split('\t');
        if (entry.size() != 6 || entry[1] != key)
            continue;
        app.setDesktopFileName("org.danaos." + key);
        DK::installThemeWatch();
        auto title = entry[DK::rtl() ? 3 : 2];
        app.setApplicationDisplayName(title);
        Suite::Window w(key, title, app.arguments().value(2));
        if (!w.personal() && !w.documents() && !w.media() && !w.systemTools() && !w.extra())
            return 3;
        w.show();
        return app.exec();
    }
    return 2;
}
