#pragma once
#include <QtDBus>
#include <QTimer>
struct Notice {
    uint id;
    QString app, title, body;
    QStringList actions;
};
class Notifications : public QObject, protected QDBusContext {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.Notifications")
    uint serial = 0;
    QHash<uint, QString> senders;
    QHash<uint, int> revisions;
    QHash<uint, QStringList> validActions;
    void finish(uint id, uint reason) {
        if (!senders.remove(id))
            return;
        revisions.remove(id);
        validActions.remove(id);
        for (auto &n : history)
            if (n.id == id)
                n.actions.clear();
        emit NotificationClosed(id, reason);
    }

  public:
    QList<Notice> history;
    std::function<void(Notice, int)> banner;
    std::function<void(uint)> hide;
    std::function<bool()> inhibited;
    void clear() {
        for (auto id : senders.keys())
            finish(id, 2);
        history.clear();
    }
    void activate(uint id, QString key) {
        if ((inhibited && inhibited()) || !validActions.value(id).contains(key))
            return;
        history.removeIf([id](auto &n) { return n.id == id; });
        emit ActionInvoked(id, key);
        finish(id, 2);
        if (hide)
            hide(id);
    }
  public slots:
    QStringList GetCapabilities() { return {"actions", "body"}; }
    QString GetServerInformation(QString &vendor, QString &version, QString &spec) {
        vendor = "DanaOS";
        version = "1.0";
        spec = "1.2";
        return "DanaShell";
    }
    uint Notify(QString app, uint replace, QString, QString title, QString body, QStringList actions,
                QVariantMap hints, int expire) {
        auto who = calledFromDBus() ? message().service() : QString();
        uint id = replace && senders.contains(replace) && senders[replace] == who ? replace : ++serial;
        senders[id] = who;
        int rev = ++revisions[id];
        history.removeIf([id](auto &n) { return n.id == id; });
        Notice n{id, app.left(90), title.left(180), body.left(700), actions.mid(0, 12)};
        validActions[id].clear();
        for (int i = 0; i + 1 < n.actions.size(); i += 2)
            validActions[id].append(n.actions[i]);
        if (!hints.value("transient").toBool()) {
            history.prepend(n);
            if (history.size() > 64) {
                auto old = history.takeLast();
                finish(old.id, 2);
            }
        }
        int delay = expire < 0 ? 6000 : expire;
        if (delay)
            QTimer::singleShot(delay, this, [this, id, rev] {
                if (revisions.value(id) == rev) {
                    finish(id, 1);
                    if (hide)
                        hide(id);
                }
            });
        if (banner && (!inhibited || !inhibited()))
            banner(n, delay);
        return id;
    }
    void CloseNotification(uint id) {
        if (calledFromDBus() && message().service() != senders.value(id))
            return;
        history.removeIf([id](auto &n) { return n.id == id; });
        finish(id, 3);
        if (hide)
            hide(id);
    }
  signals:
    void NotificationClosed(uint id, uint reason);
    void ActionInvoked(uint id, QString action);
};
