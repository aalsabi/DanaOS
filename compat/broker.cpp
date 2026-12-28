#include "commands.hpp"
#include <QtCore>
#include <QtDBus>
#include <sys/socket.h>
#include <unistd.h>
// Listen on the system bus only. This object is never exported on either bus.
class ResumeObserver : public QObject {
    Q_OBJECT
    int fd;

  public:
    ResumeObserver(int socket, QObject *parent) : QObject(parent), fd(socket) {
        QDBusConnection::systemBus().connect("org.freedesktop.login1", "/org/freedesktop/login1",
                                             "org.freedesktop.login1.Manager", "PrepareForSleep", this,
                                             SLOT(sleepChanged(bool)));
    }
  private slots:
    void sleepChanged(bool preparing) {
        if (!preparing) {
            constexpr char request[] = "1 repaint 0";
            send(fd, request, sizeof(request) - 1, MSG_NOSIGNAL);
        }
    }
};

class Broker : public QObject, protected QDBusContext {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.danaos.Compat")
    QJsonObject state;
    int fd;
    bool shellOnly() {
        if (!calledFromDBus())
            return false;
        auto api = connection().interface();
        if (!api || api->serviceOwner("org.danaos.Shell").value() != message().service())
            return false;
        auto pid = api->servicePid(message().service()).value();
        auto exe = QFileInfo(QString("/proc/%1/exe").arg(pid)).canonicalFilePath();
        return !exe.isEmpty() &&
               exe == QFileInfo(QCoreApplication::applicationDirPath() + "/dana-shell")
                          .canonicalFilePath();
    }

  public:
    explicit Broker(int socket) : fd(socket) {
        new ResumeObserver(fd, this);
        auto watcher = new QSocketNotifier(fd, QSocketNotifier::Read, this);
        connect(watcher, &QSocketNotifier::activated, this, [this] {
            QByteArray raw(196608, Qt::Uninitialized);
            int n = recv(fd, raw.data(), raw.size(), 0);
            if (n <= 0) {
                if (n == 0 || errno != EAGAIN)
                    qApp->quit();
                return;
            }
            raw.truncate(n);
            auto next = QJsonDocument::fromJson(raw).object();
            if (next["version"] != 1 || !next["windows"].isArray())
                return;
            state = next;
            emit Changed(Snapshot());
        });
    }
  signals:
    void Changed(QString data);
  public slots:
    QString Snapshot() {
        return QString::fromUtf8(QJsonDocument(state).toJson(QJsonDocument::Compact));
    }
    bool DockTarget(uint id, int x, int y) {
        if (state["inhibited"].toBool(true) || !shellOnly() || x < 0 || y < 0 || x > 65535 || y > 65535)
            return false;
        auto cmd = QString("1 target %1 %2 %3").arg(id).arg(x).arg(y).toLatin1();
        return send(fd, cmd.constData(), cmd.size(), MSG_NOSIGNAL) == cmd.size();
    }
    bool MenuAction(uint id, QString name) {
        if (!id || state["inhibited"].toBool(true) || !shellOnly() || name.size() > 40)
            return false;
        for (auto raw : state["windows"].toArray()) {
            auto w = raw.toObject();
            if (w["id"].toVariant().toUInt() != id || !w["active"].toBool() || w["minimized"].toBool())
                continue;
            auto kind = Commands::kind(w["app"].toString().toStdString());
            auto action = Commands::lookup(kind, name.toStdString());
            if (!action)
                return false;
            auto cmd = QString("1 command %1 %2").arg(id).arg(action->name).toLatin1();
            return send(fd, cmd.constData(), cmd.size(), MSG_NOSIGNAL) == cmd.size();
        }
        return false;
    }
    bool Request(QString op, uint id) {
        if (state["inhibited"].toBool(true) || !shellOnly() ||
            !QStringList{"count", "workspace", "minimize", "full", "zoom", "focus", "close", "sync"}
                 .contains(op))
            return false;
        auto cmd = QString("1 %1 %2").arg(op).arg(id).toLatin1();
        return send(fd, cmd.constData(), cmd.size(), MSG_NOSIGNAL) == cmd.size();
    }
};
int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    if (app.arguments().value(1) != "--session-fd=3")
        return 2;
    int type = 0;
    socklen_t len = sizeof type;
    if (getsockopt(3, SOL_SOCKET, SO_TYPE, &type, &len) || type != SOCK_SEQPACKET)
        return 2;
    Broker b(3);
    auto bus = QDBusConnection::sessionBus();
    if (!bus.registerService("org.danaos.Compat") ||
        !bus.registerObject("/Compat", &b,
                            QDBusConnection::ExportAllSlots | QDBusConnection::ExportAllSignals))
        return 1;
    return app.exec();
}
#include "broker.moc"
