#include "native.hpp"
#include <sys/socket.h>
#include <sys/un.h>
#include <cerrno>
#include <cstring>
#include <unistd.h>
#include <sys/resource.h>
using namespace DK;
class Greeter : public QWidget {
    int transport = -1;
    bool openChannel() {
        const QByteArray path = qgetenv("GREETD_SOCK");
        sockaddr_un addr{};
        addr.sun_family = AF_UNIX;
        if (!path.startsWith('/') || path.size() >= qsizetype(sizeof(addr.sun_path)))
            return false;
        memcpy(addr.sun_path, path.constData(), path.size());
        transport = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
        if (transport < 0 || ::connect(transport, reinterpret_cast<sockaddr *>(&addr), sizeof addr))
            return false;
        ucred peer{};
        socklen_t len = sizeof peer;
        if (getsockopt(transport, SOL_SOCKET, SO_PEERCRED, &peer, &len) || peer.uid != 0)
            return false;
        auto watcher = new QSocketNotifier(transport, QSocketNotifier::Read, this);
        connect(watcher, &QSocketNotifier::activated, this, [this] { read(); });
        return true;
    }
    bool writeAll(const char *ptr, size_t n) {
        while (n) {
            auto bytes = ::send(transport, ptr, n, MSG_NOSIGNAL);
            if (bytes < 0 && errno == EINTR)
                continue;
            if (bytes <= 0)
                return false;
            n -= bytes;
            ptr += bytes;
        }
        return true;
    }
    QByteArray input;
    QLabel *message = new QLabel;
    QLineEdit *field = new QLineEdit;
    QPushButton *next = new QPushButton;
    enum Phase { User, Challenge, Starting, Cancel } phase = User;
    void send(QJsonObject request) {
        QByteArray body = QJsonDocument(request).toJson(QJsonDocument::Compact);
        quint32 size = body.size();
        field->setEnabled(false);
        next->setEnabled(false);
        if (!writeAll(reinterpret_cast<const char *>(&size), 4) || !writeAll(body.constData(), size))
            qApp->exit(1);
        body.fill(0);
    }
    void prompt(QString text, bool secret = false) {
        field->clear();
        field->setEchoMode(secret ? QLineEdit::Password : QLineEdit::Normal);
        field->setEnabled(true);
        next->setEnabled(true);
        message->setText(text);
        field->setFocus();
    }
    void reset() {
        field->clear();
        phase = Cancel;
        send({{"type", "cancel_session"}});
    }
    void response(QJsonObject r) {
        auto type = r["type"].toString();
        if (phase == Cancel) {
            phase = User;
            prompt(tr2("Enter your username", "أدخل اسم المستخدم"));
            return;
        }
        if (type == "error") {
            message->setText(tr2("Sign-in failed", "تعذر تسجيل الدخول"));
            reset();
            return;
        }
        if (type == "auth_message") {
            auto kind = r["auth_message_type"].toString();
            auto text = r["auth_message"].toString();
            phase = Challenge;
            if (kind == "secret" || kind == "visible") {
                if (kind == "secret" && QStringList{"Password:", "Password"}.contains(text.trimmed()))
                    text = tr2("Password", "كلمة المرور");
                prompt(text, kind == "secret");
                return;
            }
            if (kind == "info" || kind == "error") {
                message->setText(text);
                send({{"type", "post_auth_message_response"}, {"response", QJsonValue::Null}});
                return;
            }
            reset();
            return;
        }
        if (type != "success") {
            qApp->exit(1);
            return;
        }
        if (phase == Starting) {
            qApp->quit();
            return;
        }
        phase = Starting;
        send({{"type", "start_session"},
              {"cmd", QJsonArray{"/usr/bin/dana-session"}},
              {"env", QJsonArray{"XDG_SESSION_TYPE=wayland", "XDG_CURRENT_DESKTOP=DanaOS"}}});
    }
    void read() {
        char data[4096];
        auto count = ::recv(transport, data, sizeof data, MSG_DONTWAIT);
        if (count < 0 && (errno == EINTR || errno == EAGAIN))
            return;
        if (count <= 0) {
            qApp->exit(1);
            return;
        }
        input.append(data, count);
        while (input.size() >= 4) {
            quint32 size;
            memcpy(&size, input.constData(), 4);
            if (size > 65536 || size == 0) {
                qApp->exit(1);
                return;
            }
            if (input.size() < size + 4)
                return;
            auto value = QJsonDocument::fromJson(input.mid(4, size)).object();
            input.remove(0, 4 + size);
            response(value);
        }
    }

  public:
    Greeter() {
        auto outer = new QVBoxLayout(this);
        outer->setAlignment(Qt::AlignCenter);
        outer->setSpacing(14);
        auto time = new QLabel;
        time->setAlignment(Qt::AlignCenter);
        time->setStyleSheet("font-size:66px;font-weight:600;color:white;");
        auto tick = [=] { time->setText(QTime::currentTime().toString("HH:mm")); };
        auto clock = new QTimer(this);
        connect(clock, &QTimer::timeout, this, tick);
        clock->start(10000);
        tick();
        outer->addWidget(time);
        auto card = new QFrame;
        card->setObjectName("login");
        card->setFixedWidth(370);
        card->setStyleSheet("QFrame#login{background:rgba(247,250,255,218);border-radius:22px;} "
                            "QLabel{color:#1e293b;}");
        auto form = new QVBoxLayout(card);
        form->setContentsMargins(28, 25, 28, 25);
        form->setSpacing(14);
        auto title = new QLabel(tr2("DanaOS", "دانة"));
        title->setStyleSheet("font-weight:600;font-size:22px;");
        form->addWidget(title);
        message->setWordWrap(true);
        message->setTextFormat(Qt::PlainText);
        message->setBuddy(field);
        form->addWidget(message);
        form->addWidget(field);
        next->setText(tr2("Continue", "متابعة"));
        next->setDefault(true);
        form->addWidget(next);
        auto cancel = new QPushButton(tr2("Start over", "البدء من جديد"));
        form->addWidget(cancel);
        outer->addWidget(card);
        outer->addWidget(new QLabel(
            tr2("Control + Space   •   English / العربية", "Control + Space   •   العربية / English")));
        connect(next, &QPushButton::clicked, this, [this] {
            if (phase == User) {
                if (field->text().trimmed().isEmpty())
                    return;
                auto name = field->text().trimmed();
                field->clear();
                send({{"type", "create_session"}, {"username", name}});
            } else if (phase == Challenge) {
                auto answer = field->text();
                field->clear();
                send({{"type", "post_auth_message_response"}, {"response", answer}});
                answer.fill(QChar(0));
            }
        });
        connect(field, &QLineEdit::returnPressed, next, &QPushButton::click);
        connect(cancel, &QPushButton::clicked, this, [this] {
            if (field->isEnabled() && phase == Challenge)
                reset();
            else
                field->clear();
        });
        field->setEnabled(false);
        next->setEnabled(false);
        QTimer::singleShot(0, this, [this] {
            if (!openChannel()) {
                qApp->exit(1);
                return;
            }
            prompt(tr2("Username", "اسم المستخدم"));
        });
    }
    ~Greeter() override {
        if (transport >= 0)
            ::close(transport);
    }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        landscape(p, rect(), false);
    }
};
int main(int argc, char **argv) {
    if (geteuid() == 0 || qEnvironmentVariableIsEmpty("GREETD_SOCK"))
        return 2;
    rlimit limit{0, 0};
    if (setrlimit(RLIMIT_CORE, &limit) != 0)
        return 1;
    QApplication a(argc, argv);
    if (a.platformName() != "wayland")
        return 2;
    a.setStyle("Fusion");
    applyTheme();
    if (QFileInfo("/etc/danaos/greeter-ar").isFile())
        a.setLayoutDirection(Qt::RightToLeft);
    Greeter g;
    g.showFullScreen();
    return a.exec();
}
