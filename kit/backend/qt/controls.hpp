#pragma once
#include "native.hpp"
namespace DK {
inline QLabel *label(QString text) {
    auto l = new QLabel(text);
    l->setTextFormat(Qt::PlainText);
    l->setWordWrap(true);
    return l;
}
inline QPushButton *push(QBoxLayout *area, QString text, std::function<void()> fn) {
    auto b = new QPushButton(text);
    area->addWidget(b);
    QObject::connect(b, &QPushButton::clicked, b, std::move(fn));
    return b;
}
inline void run(QWidget *owner, QString exe, QStringList args, QLabel *status,
                std::function<void(bool, QString)> callback = {}) {
    auto p = new QProcess(owner);
    if (exe == "pw-dump" ||
        (exe == "flatpak" &&
         QStringList{"list", "info", "remotes", "remote-ls", "search"}.contains(args.value(0))))
        QObject::connect(owner, &QObject::destroyed, p, [p] {
            if (p->state() != QProcess::NotRunning) {
                p->disconnect();
                p->kill();
                p->waitForFinished(500);
            }
        });
    p->setProcessChannelMode(exe == "pw-dump" ? QProcess::SeparateChannels : QProcess::MergedChannels);
    status->setText(tr2("Working…", "قيد التنفيذ…"));
    QObject::connect(p, &QProcess::errorOccurred, status, [=](auto e) {
        if (e == QProcess::FailedToStart) {
            status->setText(p->errorString());
            if (callback)
                callback(false, {});
            p->deleteLater();
        }
    });
    QObject::connect(p, &QProcess::finished, status, [=](int code, QProcess::ExitStatus result) {
        bool ok = code == 0 && result == QProcess::NormalExit;
        auto s = QString::fromUtf8(p->readAll()).trimmed();
        status->setText(s.isEmpty() ? (ok ? tr2("Done", "تم") : tr2("Failed", "تعذّر التنفيذ"))
                                    : s.left(360));
        if (callback)
            callback(ok, s);
        p->deleteLater();
    });
    if (exe == "pw-dump" || exe == "wpctl" || exe == "nmcli" || exe == "bluetoothctl" ||
        exe == "wlr-randr") {
        auto env = QProcessEnvironment::systemEnvironment();
        env.insert("LC_ALL", "C.UTF-8");
        p->setProcessEnvironment(env);
        QTimer::singleShot(25000, p, [p] {
            if (p->state() != QProcess::NotRunning)
                p->kill();
        });
    }
    p->start(exe, args);
    p->closeWriteChannel();
}
} // namespace DK
