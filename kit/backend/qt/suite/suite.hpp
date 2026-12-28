#pragma once
#include "native.hpp"
#include "../../../languages.hpp"
#include "region.hpp"
#include "controls.hpp"
#include "texttools.hpp"
using namespace DK;
namespace Suite {
using Fn = std::function<void()>;
using Result = std::function<void(QString)>;
using Paths = QStandardPaths;
inline QString T(const char *e, const char *a) {
    return tr2(e, a);
}
inline QString storage() {
    auto path = Paths::writableLocation(Paths::GenericDataLocation) + "/danaos/suite";
    QDir().mkpath(path);
    return path;
}
inline QString helper() {
    return QCoreApplication::applicationDirPath() + "/../libexec/danaos/suite-services";
}
inline QString readFile(QString path, int max = 4194304) {
    if (path.isEmpty())
        return {};
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.read(max)) : QString();
}
inline bool writeData(QString path, QByteArray data) {
    QSaveFile f(path);
    return !path.isEmpty() && f.open(QIODevice::WriteOnly) && f.write(data) == data.size() &&
           f.commit();
}
inline QString timeStamp() {
    return QDateTime::currentDateTime().toString("yyyyMMdd-hhmmss-zzz");
}
inline QSettings db() {
    return QSettings(storage() + "/data.ini", QSettings::IniFormat);
}
inline QStringList records(QString key) {
    return db().value(key).toStringList();
}
inline void remember(QString key, QString value) {
    if (value.trimmed().isEmpty())
        return;
    auto v = records(key);
    v.removeAll(value);
    v.prepend(value);
    db().setValue(key, v.mid(0, 500));
}
inline void openPage(QString url) {
    QDesktopServices::openUrl(QUrl(url));
}
inline QString urlPart(QString s) {
    return QString::fromLatin1(QUrl::toPercentEncoding(s));
}
struct Window : Frame {
    QString id, fileArg;
    QVBoxLayout *area;
    QLabel *state;
    Window(QString id, QString title, QString arg);
    ~Window() override;
    QHBoxLayout *row() {
        auto r = new QHBoxLayout;
        area->addLayout(r);
        return r;
    }
    QPushButton *action(QBoxLayout *r, QString name, Fn fn) {
        auto b = push(r, name, fn);
        b->setMinimumHeight(36);
        b->setMinimumWidth(b->fontMetrics().horizontalAdvance(name) + 31);
        return b;
    }
    QLineEdit *field(QBoxLayout *r, QString hint, QString val = {}) {
        auto l = new QLineEdit(val);
        l->setPlaceholderText(hint);
        l->setAccessibleName(hint);
        r->addWidget(l, 1);
        return l;
    }
    QComboBox *choice(QBoxLayout *r, QStringList options) {
        auto c = new QComboBox;
        c->addItems(options);
        r->addWidget(c);
        return c;
    }
    QListWidget *list(QStringList values = {}) {
        auto l = new QListWidget;
        l->addItems(values);
        l->setAlternatingRowColors(true);
        l->setSpacing(3);
        area->addWidget(l, 1);
        return l;
    }
    QPlainTextEdit *output() {
        auto t = new QPlainTextEdit;
        t->setReadOnly(true);
        t->setMaximumBlockCount(5000);
        area->addWidget(t, 1);
        return t;
    }
    void showStatus(QString s) {
        state->setText(s.left(240));
        state->setToolTip(s.left(2000));
    }
    void run(QString cmd, QStringList args, Result success = {}, QByteArray input = {},
             int timeout = 60000);
    void task(QStringList args, Result success = {}, QByteArray input = {}, int timeout = 60000) {
        run(helper(), args, success, input, timeout);
    }
    void start(QString cmd, QStringList args = {}) {
        static const QHash<QString, QString> names{{"kaller", "org.unscale.kaller"},
                                                   {"keepassxc", "org.keepassxc.KeePassXC"},
                                                   {"mailcraft", "io.github.billsecond.mailcraft"},
                                                   {"vlc", "vlc"},
                                                   {"brave-browser", "brave-browser"},
                                                   {"soundcraft", "ai.storyteller.soundcraft"},
                                                   {"/opt/TradingView/tradingview", "tradingview"},
                                                   {"blueman-manager", "blueman-manager"},
                                                   {"blueman-sendto", "blueman-sendto"},
                                                   {"xtigervncviewer", "xtigervncviewer"},
                                                   {"/opt/bluebubbles/bluebubbles", "bluebubbles"}};
        QProcess app;
        if (names.contains(cmd)) {
            auto languages = launchLanguages(names[cmd]);
            if (languages.isEmpty())
                languages = rtl() ? "ar:en" : "en";
            auto env = QProcessEnvironment::systemEnvironment();
            env.remove("LC_ALL");
            env.insert("LANGUAGE", languages);
            auto locale = messageLocale(languages);
            if (!locale.isEmpty()) {
                env.insert("LANG", locale);
                env.insert("LC_MESSAGES", locale);
            }
            app.setProcessEnvironment(env);
            if (cmd == "brave-browser" || cmd == "/opt/TradingView/tradingview")
                args.prepend("--lang=" + languages.section(':', 0, 0));
        }
        app.setProgram(cmd);
        app.setArguments(args);
        if (!app.startDetached())
            showStatus(T("Could not start ", "تعذّر تشغيل ") + cmd);
    }
    void launch(QString tool, QString arg = {}) {
        QStringList args{tool};
        if (!arg.isEmpty())
            args << arg;
        start(QCoreApplication::applicationFilePath(), args);
    }
    void tick(int ms, Fn f) {
        auto t = new QTimer(this);
        connect(t, &QTimer::timeout, this, f);
        t->start(ms);
    }
    void history(QListWidget *l, QString key, QString v) {
        remember(key, v);
        l->clear();
        l->addItems(records(key));
    }
    void dictate(QBoxLayout *bar, QLineEdit *input) {
        auto button = action(bar, T("Dictate", "إملاء"), [] {});
        button->setObjectName("dictate");
        connect(button, &QPushButton::clicked, this, [=, this] {
            if (QMessageBox::question(
                    this, windowTitle(),
                    T("Record six seconds using the microphone and transcribe locally?",
                      "تسجيل ست ثوانٍ من الميكروفون وتحويلها إلى نص على الجهاز؟"),
                    QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes)
                return;
            task(
                {"dictate", rtl() ? "ar" : "en"},
                [=](QString s) {
                    input->insert(s);
                    input->setFocus();
                },
                {}, 90000);
            showStatus(T("Recording for 6 seconds, then transcribing locally…",
                         "تسجيل لمدة ٦ ثوانٍ ثم تحويل الكلام محليًا…"));
        });
    }
    bool extra();
    bool personal();
    bool documents();
    bool media();
    bool systemTools();
};
void checkAlarms();
} // namespace Suite
