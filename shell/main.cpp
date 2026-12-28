#include "../compat/commands.hpp"
#include "../compat/actions.hpp"
#include "native.hpp"
#include "appearance.hpp"
#include "labels.hpp"
#include "region.hpp"
#include "../kit/flatlaunch.hpp"
#include "Calculator.hpp"
#include "CommandSymbol.hpp"
#include "InstallStamp.hpp"
#include "ColorScheme.hpp"
#include "Notifications.hpp"
#include <LayerShellQt/Window>
#include <LayerShellQt/Shell>
#include <QFileSystemWatcher>
using namespace DK;
using Layer = LayerShellQt::Window;
using namespace std::chrono_literals;
namespace {
const QStringList names{"Delver",  "Apps",     "Notes", "Preview",
                        "Capture", "Software", "Disks", "Settings"};
QString executable(QString name) {
    return "dana-" + name.toLower();
}
QIcon externalIcon(const QString &id, QIcon original) {
    const auto terminal = DanaNames::terminalIcon(id.toLower().toStdString());
    if (!terminal.empty())
        return glyph(QString::fromStdString(terminal), 128);
    return QIcon(TileTheme().render(id, original));
}
QString human(QString name) {
    if (name == "Disks")
        return tr2("Disk Utility", "أداة الأقراص");
    if (name == "Apps")
        return tr2("Apps", "التطبيقات");
    if (rtl())
        return appTitle("org.danaos." + name, name);
    if (name == "Settings")
        return "System Settings";
    if (name == "Capture")
        return "Screen Capture";
    return name;
}
QString appId(QString key) {
    return "org.danaos." + key;
}
bool live() {
    return QGuiApplication::platformName() == "wayland";
}
void pin(QWidget *w, Layer::Anchors edge, Layer::Layer level, int zone, QMargins margins = {},
         bool keys = false) {
    w->setWindowFlags(Qt::FramelessWindowHint | Qt::Tool | Qt::WindowDoesNotAcceptFocus);
    if (keys)
        w->setWindowFlag(Qt::WindowDoesNotAcceptFocus, false);
    w->setAttribute(Qt::WA_TranslucentBackground);
    w->setAttribute(Qt::WA_NativeWindow);
    if (live()) {
        auto surface = Layer::get(w->windowHandle());
        surface->setScope("dana-" + w->objectName());
        surface->setAnchors(edge);
        surface->setLayer(level);
        surface->setExclusiveZone(zone);
        surface->setMargins(margins);
        surface->setKeyboardInteractivity(keys ? Layer::KeyboardInteractivityExclusive
                                               : Layer::KeyboardInteractivityNone);
    }
}
class Background : public QWidget {
  public:
    QPixmap pix;
    std::function<void()> tapped;
    void paintEvent(QPaintEvent *) override {
        if (pix.size() != size()) {
            pix = QPixmap(size());
            QPainter painter(&pix);
            auto mode = prefs().value("wallpaper", 2).toInt();
            landscape(painter, rect(), mode == 2 ? dark() : mode == 1);
        }
        QPainter p(this);
        p.drawPixmap(0, 0, pix);
    }
    void mousePressEvent(QMouseEvent *) override {
        if (tapped)
            tapped();
    }
};
class Glass : public QWidget {
  public:
    int radius = 24;
    int alpha = 194;
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        if (live() && isWindow())
            p.setCompositionMode(QPainter::CompositionMode_Source);
        p.fillRect(rect(), Qt::transparent);
        p.setCompositionMode(QPainter::CompositionMode_SourceOver);
        const auto box = QRectF(rect()).adjusted(.5, .5, -.5, -.5);
        bool opaque =
            prefs().value("opaque", false).toBool() || prefs().value("increaseContrast").toBool();
        int a = opaque ? 255 : alpha;
        if (!radius) {
            p.fillRect(rect(), dark() ? QColor(12, 18, 30, a) : QColor(245, 251, 255, a));
            return;
        }
        QLinearGradient surface(0, 0, 0, height());
        surface.setColorAt(0, dark() ? QColor(53, 57, 67, a) : QColor(252, 253, 255, a));
        surface.setColorAt(.53, dark() ? QColor(35, 38, 48, a) : QColor(240, 244, 249, a));
        surface.setColorAt(1, dark() ? QColor(41, 46, 55, a) : QColor(246, 248, 254, a));
        QLinearGradient edge(0, 0, width(), height());
        edge.setColorAt(0, QColor(255, 255, 255, dark() ? 100 : 240));
        edge.setColorAt(.38, QColor(255, 255, 255, dark() ? 36 : 128));
        edge.setColorAt(.8, QColor(174, 196, 215, 85));
        edge.setColorAt(1, QColor(255, 255, 255, dark() ? 100 : 230));
        p.setBrush(surface);
        p.setPen(QPen(QBrush(edge), 1.25));
        p.drawRoundedRect(box, radius, radius);
        p.setBrush(Qt::NoBrush);
        p.setPen(QColor(80, 98, 120, 22));
        p.drawRoundedRect(box.adjusted(1, 1, -1, -1), radius - 1, radius - 1);
    }
};
class Dock : public Glass {
    int hover = -1;
    QList<QToolButton *> icons;
    QMap<QString, QToolButton *> recentApps;
    QStringList visibleApps;
    QFrame *runningDivider = new QFrame;
    QBoxLayout *row;
    QFrame *line = new QFrame;
    QStringList order;
    QToolButton *dragging = nullptr;
    QPoint origin;
    bool moved = false;
    bool vertical() const { return edge != Layer::AnchorBottom; }
    void place(bool hidden) {
        if (!live() || !windowHandle())
            return;
        auto surface = Layer::get(windowHandle());
        int m = hidden ? -70 : 9;
        surface->setAnchors(edge);
        surface->setExclusiveZone(prefs().value("hideDock", false).toBool() ? 0 : 76);
        surface->setMargins({edge == Layer::AnchorLeft ? m : 0, 0, edge == Layer::AnchorRight ? m : 0,
                             vertical() ? 0 : m});
    }

  public:
    Layer::Anchor edge = Layer::AnchorBottom;
    void configure() {
        alpha = 95 + tintLevel();
        for (auto it = recentApps.cbegin(); it != recentApps.cend(); ++it) {
            auto name = appTitle(it.key(), it.key().section('.', -1));
            auto icon =
                externalIcon(it.key(), qvariant_cast<QIcon>(it.value()->property("externalArt")));
            if (!icon.isNull())
                it.value()->setIcon(icon);
            it.value()->setToolTip(name);
            it.value()->setAccessibleName(name);
        }
        for (auto button : icons) {
            auto id = button->property("artwork").toString();
            auto name = id == "Trash"    ? tr2("Trash", "سلة المهملات")
                        : id == "folder" ? tr2("Downloads", "التنزيلات")
                                         : human(id);
            button->setToolTip(name);
            button->setAccessibleName(name);
        }
        for (auto icon : icons) {
            auto id = icon->property("artwork").toString();
            icon->setIcon(glyph(id == "folder" ? "folder.downloads" : id, 128));
        }
        auto setting = prefs().value("dockEdge").toString();
        edge = setting == "left"    ? Layer::AnchorLeft
               : setting == "right" ? Layer::AnchorRight
                                    : Layer::AnchorBottom;
        row->setDirection(vertical() ? QBoxLayout::TopToBottom : QBoxLayout::LeftToRight);
        line->setFixedSize(vertical() ? QSize(39, 1) : QSize(1, 39));
        runningDivider->setFixedSize(line->size());
        row->invalidate();
        auto size = row->sizeHint();
        setFixedSize(vertical() ? QSize(74, size.height()) : QSize(size.width(), 74));
        place(false);
        update();
    }
    QPoint position(QSize screen) const {
        if (!vertical())
            return {(screen.width() - width()) / 2, screen.height() - height() - 9};
        return {edge == Layer::AnchorLeft ? 9 : screen.width() - width() - 9,
                (screen.height() - height()) / 2};
    }
    QSet<QString> running;
    std::function<void(QString)> bringForward;
    void syncExternal(const QJsonArray &windows) {
        QStringList ids;
        for (auto raw : windows) {
            auto w = raw.toObject();
            auto app = w["app"].toString();
            if (app.isEmpty() || app.startsWith("org.danaos.") || w["parent"].toInt() ||
                ids.contains(app))
                continue;
            ids << app;
        }
        auto size = screen()->size();
        int span = vertical() ? size.height() - 42 : size.width() - 12;
        int limit = qBound(0, (span - 610) / 57, 4);
        ids = ids.mid(0, limit);
        if (ids == visibleApps)
            return;
        visibleApps = ids;
        for (auto b : recentApps) {
            row->removeWidget(b);
            b->hide();
            b->deleteLater();
        }
        recentApps.clear();
        runningDivider->setVisible(!ids.isEmpty());
        for (const auto &app : ids) {
            auto label = app.section('.', -1);
            auto b = button({}, appTitle(app, label));
            b->setFixedSize(52, 54);
            b->setStyleSheet("border:0;background:transparent;padding:0");
            QIcon icon;
            if (QRegularExpression("^[a-zA-Z0-9_.-]{1,140}$").match(app).hasMatch()) {
                icon = QIcon::fromTheme(app);
                if (icon.isNull())
                    icon = QIcon::fromTheme(label.toLower());
            }
            b->setProperty("externalArt", icon);
            icon = externalIcon(app, icon);
            if (icon.isNull()) {
                QPixmap tile(120, 120);
                tile.fill(Qt::transparent);
                QPainter p(&tile);
                p.setRenderHint(QPainter::Antialiasing);
                int hue = qHash(app, 1) % 360;
                QLinearGradient tint(0, 0, 120, 120);
                tint.setColorAt(0, QColor::fromHsv(hue, 130, 245));
                tint.setColorAt(1, QColor::fromHsv((hue + 22) % 360, 210, 175));
                p.setBrush(tint);
                p.setPen(QPen(QColor(255, 255, 255, 150), 2));
                p.drawRoundedRect(QRectF(2, 2, 116, 116), 30, 30);
                QFont f = font();
                f.setPixelSize(66);
                f.setBold(true);
                p.setFont(f);
                p.setPen(Qt::white);
                p.drawText(tile.rect(), Qt::AlignCenter, label.left(1).toUpper());
                p.end();
                icon = QIcon(tile);
            }
            b->setIcon(icon);
            b->setIconSize({46, 46});
            row->insertWidget(row->indexOf(line), b);
            recentApps.insert(app, b);
            connect(b, &QToolButton::clicked, this, [this, app] {
                if (bringForward)
                    bringForward(app);
            });
            b->show();
        }
        configure();
    }
    std::function<void(QString)> open;
    QString orderKey;
    std::function<void()> reordered;
    QPoint target(QString app) const {
        if (auto b = recentApps.value(app))
            return position(screen()->size()) + b->geometry().center() - QPoint(21, 21);
        app = app.section('.', -1);
        int index = order.indexOf(app);
        if (index < 0)
            index = order.indexOf("Apps");
        return position(screen()->size()) + icons[index]->geometry().center() - QPoint(21, 21);
    }
    explicit Dock(QString screenName = {}) {
        orderKey = screenName.isEmpty() ? "dockOrder" : "dockOrder-" + screenName;
        setObjectName("dock");
        radius = 26;
        alpha = 137;
        row = new QHBoxLayout(this);
        row->setContentsMargins(10, 8, 10, 10);
        row->setSpacing(5);
        for (auto key : prefs().value(orderKey).toStringList())
            if (names.contains(key) && !order.contains(key))
                order << key;
        for (auto key : names)
            if (!order.contains(key))
                order << key;
        auto items = order;
        items << "folder" << "Trash";
        for (auto k : items) {
            if (k == "folder") {
                runningDivider->setStyleSheet("background:rgba(47,64,96,80)");
                row->addWidget(runningDivider, 0, Qt::AlignCenter);
                runningDivider->hide();
                line->setFixedSize(1, 39);
                line->setStyleSheet("background:rgba(47,64,96,80)");
                row->addWidget(line, 0, Qt::AlignCenter);
            }
            QString tip = k == "Trash"    ? tr2("Trash", "سلة المهملات")
                          : k == "folder" ? tr2("Downloads", "التنزيلات")
                                          : human(k);
            auto b = button({}, tip);
            b->setFixedSize(52, 54);
            b->setProperty("artwork", k);
            b->setIconSize({46, 46});
            b->setStyleSheet("border:0;background:transparent;padding:0;");
            b->installEventFilter(this);
            icons << b;
            row->addWidget(b);
            connect(b, &QToolButton::clicked, this, [this, k] {
                if (open)
                    open(k);
            });
        }
        configure();
    }
    bool eventFilter(QObject *obj, QEvent *e) override {
        auto icon = qobject_cast<QToolButton *>(obj);
        if (icon && e->type() == QEvent::MouseButtonPress &&
            static_cast<QMouseEvent *>(e)->button() == Qt::LeftButton &&
            icons.indexOf(icon) < order.size()) {
            dragging = icon;
            moved = false;
            origin = static_cast<QMouseEvent *>(e)->globalPosition().toPoint();
        } else if (dragging == icon && icon && e->type() == QEvent::MouseMove) {
            auto point = static_cast<QMouseEvent *>(e)->globalPosition().toPoint();
            if (!moved && (point - origin).manhattanLength() < qApp->startDragDistance())
                return false;
            moved = true;
            int from = icons.indexOf(icon);
            for (int i = 0; i < order.size(); ++i) {
                if (i == from || !icons[i]->geometry().contains(mapFromGlobal(point)))
                    continue;
                row->removeWidget(icon);
                row->insertWidget(i, icon);
                icons.move(from, i);
                order.move(from, i);
                update();
                break;
            }
            return true;
        } else if (dragging == icon && icon && e->type() == QEvent::MouseButtonRelease) {
            dragging = nullptr;
            if (moved) {
                icon->setDown(false);
                prefs().setValue(orderKey, order);
                if (reordered)
                    reordered();
                return true;
            }
        }
        if (e->type() == QEvent::Enter || e->type() == QEvent::Leave) {
            int active =
                e->type() == QEvent::Enter ? icons.indexOf(qobject_cast<QToolButton *>(obj)) : -1;
            if (prefs().value("magnify", true).toBool() &&
                !prefs().value("reduceMotion", false).toBool()) {
                hover = active;
                for (int i = 0; i < icons.size(); i++) {
                    int s = hover < 0 ? 46 : qMax(46, 54 - 5 * qAbs(i - hover));
                    icons[i]->setIconSize({s, s});
                }
            }
        }
        return false;
    }
    void paintEvent(QPaintEvent *e) override {
        Glass::paintEvent(e);
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(Qt::NoPen);
        p.setBrush(palette().color(QPalette::Text));
        for (auto b : recentApps) {
            auto center = b->geometry().center();
            p.drawEllipse(vertical() ? QPointF(edge == Layer::AnchorLeft ? 5 : width() - 5, center.y())
                                     : QPointF(center.x(), height() - 6),
                          2.2, 2.2);
        }
        for (int i = 0; i < order.size(); ++i) {
            if (!running.contains(order[i]))
                continue;
            auto center = icons[i]->geometry().center();
            p.drawEllipse(vertical() ? QPointF(edge == Layer::AnchorLeft ? 5 : width() - 5, center.y())
                                     : QPointF(center.x(), height() - 6),
                          2.2, 2.2);
        }
    }
    void leaveEvent(QEvent *) override { place(prefs().value("hideDock", false).toBool()); }
    void enterEvent(QEnterEvent *) override { place(false); }
};
class Panel : public Glass {
  public:
    std::function<void()> dismiss;
    void keyPressEvent(QKeyEvent *e) override {
        if (e->key() == Qt::Key_Escape && dismiss)
            dismiss();
        else
            QWidget::keyPressEvent(e);
    }
};
#include "MenuLayer.hpp"
QLabel *textLine(QString text, bool strong = false) {
    auto l = new QLabel(text);
    l->setTextFormat(Qt::PlainText);
    l->setWordWrap(true);
    if (strong)
        l->setStyleSheet("font-weight:600;font-size:16px");
    return l;
}
void systemQuery(QObject *parent, QString app, QStringList args,
                 std::function<void(QString, bool)> done) {
    auto p = new QProcess(parent);
    p->setProcessChannelMode(QProcess::MergedChannels);
    QObject::connect(p, &QProcess::finished, p, [=](int code, QProcess::ExitStatus e) {
        done(QString::fromUtf8(p->readAll()).trimmed(), code == 0 && e == QProcess::NormalExit);
        p->deleteLater();
    });
    QObject::connect(p, &QProcess::errorOccurred, p, [=](auto error) {
        if (error == QProcess::FailedToStart) {
            done({}, false);
            p->deleteLater();
        }
    });
    QTimer::singleShot(3500, p, [p] {
        if (p->state() != QProcess::NotRunning)
            p->kill();
    });
    p->start(app, args);
}
class Shell : public QObject, protected QDBusContext {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.danaos.Shell")
    QDBusConnection bus = QDBusConnection::sessionBus();
    Notifications notices;
    QJsonObject active, state;
    QPointer<Panel> panel;
    QString panelName, menuWindow, appOwner;
    QString watchedPath, watchedInterface, watchedEvent;
    QTimer menuRefresh;
    QProcess importer;
    QJsonObject lastFocus;
    QJsonArray imported;
    int epoch = 0;
    void writeImport(QJsonObject data) {
        if (importer.state() == QProcess::Running)
            importer.write(QJsonDocument(data).toJson(QJsonDocument::Compact) + "\n");
    }
    void focusImport() {
        auto next = Actions::focus(active, state);
        if (lastFocus == next)
            return;
        lastFocus = next;
        imported = {};
        next["epoch"] = ++epoch;
        writeImport(next);
    }
    void startMenus() {
        if (!live())
            return;
        auto path = QCoreApplication::applicationDirPath() + "/../libexec/danaos/dana-menus";
        if (!QFileInfo(path).isExecutable())
            return;
        connect(&importer, &QProcess::started, this, [this] {
            lastFocus = {};
            focusImport();
        });
        connect(&importer, &QProcess::readyReadStandardOutput, this, [this] {
            while (importer.canReadLine()) {
                auto reply = QJsonDocument::fromJson(importer.readLine()).object();
                if (reply["epoch"].toInt() != epoch || lastFocus.isEmpty() ||
                    state["inhibited"].toBool(true))
                    continue;
                auto tree = reply["items"].toArray();
                if (tree == imported)
                    continue;
                imported = tree;
                rebuild();
            }
        });
        connect(&importer, &QProcess::finished, this, [this] {
            imported = {};
            lastFocus = {};
            ++epoch;
            rebuild();
            QTimer::singleShot(3000, this, [this] { importer.start(); });
        });
        importer.setProcessChannelMode(QProcess::ForwardedErrorChannel);
        importer.start(path, {});
    }
    static QString commandLabel(const QString &label) {
        if (!rtl())
            return label;
        static const QHash<QString, QString> known{{"File", "ملف"},
                                                   {"Edit", "تحرير"},
                                                   {"View", "عرض"},
                                                   {"Go", "انتقال"},
                                                   {"Tab", "لسان"},
                                                   {"Window", "نافذة"},
                                                   {"Help", "مساعدة"},
                                                   {"Tools", "أدوات"},
                                                   {"Bookmarks", "الإشارات المرجعية"},
                                                   {"History", "السجل"},
                                                   {"Format", "تنسيق"},
                                                   {"Insert", "إدراج"},
                                                   {"Find", "بحث"},
                                                   {"New", "جديد"},
                                                   {"Open", "فتح"},
                                                   {"Open Recent", "فتح الأخير"},
                                                   {"Save", "حفظ"},
                                                   {"Save As", "حفظ باسم"},
                                                   {"Close", "إغلاق"},
                                                   {"Quit", "إنهاء"},
                                                   {"Undo", "تراجع"},
                                                   {"Redo", "إعادة"},
                                                   {"Cut", "قص"},
                                                   {"Copy", "نسخ"},
                                                   {"Paste", "لصق"},
                                                   {"Select All", "تحديد الكل"},
                                                   {"Preferences", "التفضيلات"},
                                                   {"Settings", "الإعدادات"},
                                                   {"Print", "طباعة"},
                                                   {"Zoom In", "تكبير"},
                                                   {"Zoom Out", "تصغير"},
                                                   {"Full Screen", "ملء الشاشة"},
                                                   {"Wrap Text", "التفاف النص"},
                                                   {"About", "حول"}};
        QString bare = label;
        if (bare.endsWith("…"))
            bare.chop(1);
        else if (bare.endsWith("..."))
            bare.chop(3);
        return known.contains(bare) ? known.value(bare) + label.mid(bare.size()) : label;
    }
    void addImported(QMenu *target, QJsonArray items, int depth = 0) {
        if (depth > 5)
            return;
        for (auto value : items) {
            auto item = value.toObject();
            if (item["separator"].toBool()) {
                target->addSeparator();
                continue;
            }
            auto label = commandLabel(item["label"].toString());
            if (item.contains("children")) {
                auto child = target->addMenu(label);
                child->setEnabled(item["enabled"].toBool());
                addImported(child, item["children"].toArray(), depth + 1);
                continue;
            }
            auto token = item["token"].toString();
            auto key = item["shortcut"].toString();
            if (!key.isEmpty())
                label += "\t" + key;
            auto a = target->addAction(label, this, [this, rev = epoch, token] {
                if (rev != epoch || lastFocus.isEmpty() || token.isEmpty() ||
                    state["inhibited"].toBool(true))
                    return;
                writeImport({{"epoch", rev}, {"invoke", token}});
            });
            static const QHash<QString, QString> symbols{
                {"new tab", "newTab"}, {"new window", "newWindow"}, {"new", "newFile"},
                {"open", "openFile"}, {"print", "print"}, {"find", "find"},
                {"zoom in", "zoomIn"}, {"zoom out", "zoomOut"}, {"reload", "reload"}};
            auto raw = item["label"].toString().toLower();
            raw.remove(QRegularExpression("[.…]+$"));
            a->setProperty("commandSymbol", symbols.value(raw));
            a->setEnabled(item["enabled"].toBool() && !token.isEmpty());
            if (item.contains("checked")) {
                a->setCheckable(true);
                a->setChecked(item["checked"].toBool());
            }
        }
    }

    void watchMenu(QString owner, QString path, QString interface, QString event) {
        appOwner = owner;
        watchedPath = path;
        watchedInterface = interface;
        watchedEvent = event;
        bus.connect(owner, path, interface, event, this, SLOT(actionsChanged()));
    }
    Notice pendingBanner{};
    QList<QMenu *> menus;
    QMenuBar *menu = new QMenuBar;
    QHBoxLayout *strip;
    QToolButton *clock;
    QHash<QString, QList<uint>> hidden;
    QString recent;
    QList<uint> mru;
    QStringList index;
    struct Program {
        QString path, name, arabic, icon;
    };
    using Programs = QMap<QString, Program>;
    Programs programs;
    Locations places;
    QTimer refresh;

  public:
    QHash<QScreen *, Background *> otherDisplays;
    QHash<QScreen *, Dock *> extraDocks;
    QHash<QScreen *, Glass *> extraBars;
    QHash<uint, QPoint> targets;
    QList<uint> staged;
    ~Shell() override {
        importer.disconnect(this);
        if (importer.state() != QProcess::NotRunning) {
            importer.closeWriteChannel();
            if (!importer.waitForFinished(400)) {
                importer.kill();
                importer.waitForFinished(300);
            }
        }
        qDeleteAll(extraBars);
        qDeleteAll(extraDocks);
        qDeleteAll(otherDisplays);
    }
    void updateTargets() {
        if (!live() || state["inhibited"].toBool(true))
            return;
        for (auto raw : state["windows"].toArray()) {
            auto v = raw.toObject();
            auto id = uint(v["id"].toInt());
            Dock *where = &dock;
            for (auto screen : extraDocks.keys())
                if (screen->name() == v["output"].toString())
                    where = extraDocks.value(screen);
            QPoint pos = where->target(v["app"].toString());
            if (targets.contains(id) && targets[id] == pos)
                continue;
            targets[id] = pos;
            auto m = QDBusMessage::createMethodCall("org.danaos.Compat", "/Compat", "org.danaos.Compat",
                                                    "DockTarget");
            m << id << pos.x() << pos.y();
            bus.asyncCall(m);
        }
    }
    bool eventFilter(QObject *object, QEvent *event) override {
        auto bar = qobject_cast<QMenuBar *>(object);
        if (bar && event->type() == QEvent::MouseButtonPress) {
            auto mouse = static_cast<QMouseEvent *>(event);
            if (mouse->button() == Qt::LeftButton) {
                showMenu(bar, bar->actionAt(mouse->pos()));
                return true;
            }
        }
        return QObject::eventFilter(object, event);
    }
    void showMenu(QMenuBar *bar, QAction *section, bool keyboard = false) {
        if (!section || !section->menu() || !section->isEnabled() || state["inhibited"].toBool())
            return;
        dismiss();
        auto layer = new MenuLayer;
        panel = layer;
        panelName = "menu";
        layer->setObjectName(panelName);
        layer->dismiss = [this] { dismiss(); };
        layer->invoke = [this, layer](QAction *action) {
            if (panel != layer || state["inhibited"].toBool() || !action || !action->isEnabled())
                return;
            dismiss();
            action->trigger();
        };
        if (live())
            layer->setScreen(bar->screen());
        layer->setFixedSize(live() ? bar->screen()->size() : desktop.size());
        pin(layer, Layer::Anchors(Layer::AnchorLeft | Layer::AnchorTop), Layer::LayerOverlay, -1, {},
            true);
        layer->show();
        layer->open(bar, section, keyboard);
    }
    void syncMenus() {
        for (auto bar : extraBars) {
            auto mirror = bar->findChild<QMenuBar *>();
            mirror->clear();
            for (auto action : menu->actions())
                mirror->addAction(action);
        }
    }
    QIcon statusGlyph(QString key) {
        QPixmap pm(48, 48);
        pm.fill(Qt::transparent);
        QPainter p(&pm);
        p.scale(2, 2);
        p.setRenderHint(QPainter::Antialiasing);
        QColor fg = qApp->palette().color(QPalette::Text);
        p.setPen(QPen(fg, 1.85, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        if (key == "menuSearch") {
            p.drawEllipse(QRectF(3, 3, 13.5, 13.5));
            p.drawLine(QPointF(15, 15), QPointF(20.5, 20.5));
        } else if (key == "menuControl") {
            for (int y : {4, 14}) {
                p.drawRoundedRect(QRectF(2, y, 20, 6.5), 3.25, 3.25);
                p.setBrush(fg);
                p.setPen(Qt::NoPen);
                p.drawEllipse(QPointF(y == 4 ? 6 : 18, y + 3.25), 2, 2);
                p.setBrush(Qt::NoBrush);
                p.setPen(QPen(fg, 1.6));
            }
        } else {
            p.setPen(QPen(fg, 3.2));
            p.drawEllipse(QRectF(3.5, 3.5, 17, 17));
            p.setPen(QPen(fg, 2.2, Qt::SolidLine, Qt::RoundCap));
            p.drawArc(QRectF(7.5, 7.5, 9, 9), 15 * 16, 130 * 16);
        }
        pm.setDevicePixelRatio(2);
        return QIcon(pm);
    }
    void updateStatus(QWidget *bar) {
        for (auto key : {"menuSearch", "menuControl"}) {
            auto b = bar->findChild<QToolButton *>(key);
            if (!b)
                continue;
            b->setText({});
            b->setIcon(statusGlyph(key));
            b->setIconSize({18, 18});
            b->setVisible(prefs().value(key, true).toBool());
        }
    }
    void addControls(QScreen *screen) {
        auto extra = new Dock(screen->name());
        extra->setScreen(screen);
        extra->running = dock.running;
        extra->open = dock.open;
        extra->bringForward = dock.bringForward;
        extra->syncExternal(state["windows"].toArray());
        extra->reordered = dock.reordered;
        extraDocks.insert(screen, extra);
        pin(extra, extra->edge, Layer::LayerTop, 76);
        extra->configure();
        extra->show();
        auto bar = new Glass;
        extraBars.insert(screen, bar);
        bar->setObjectName("bar");
        bar->setScreen(screen);
        bar->radius = 0;
        bar->alpha = 28;
        bar->setFixedSize(screen->size().width(), 30);
        auto row = new QHBoxLayout(bar);
        row->setContentsMargins(12, 0, 12, 0);
        auto mirror = new QMenuBar;
        mirror->setNativeMenuBar(false);
        mirror->installEventFilter(this);
        mirror->setStyleSheet(menu->styleSheet());
        row->addWidget(mirror);
        row->addStretch();
        for (auto key : {"menuSearch", "menuControl"}) {
            auto primary = top.findChild<QToolButton *>(key);
            auto b = button({}, primary->toolTip());
            b->setObjectName(key);
            b->setStyleSheet(primary->styleSheet());
            row->addWidget(b);
            connect(b, &QAbstractButton::clicked, primary, &QAbstractButton::click);
        }
        updateStatus(bar);
        auto clockCopy = button(clock->text(), clock->toolTip());
        clockCopy->setStyleSheet(clock->styleSheet());
        row->addWidget(clockCopy);
        connect(&refresh, &QTimer::timeout, clockCopy,
                [this, clockCopy] { clockCopy->setText(clock->text()); });
        connect(clockCopy, &QToolButton::clicked, bar, [this] { Toggle("notifications"); });
        pin(bar, Layer::Anchors(Layer::AnchorTop | Layer::AnchorLeft | Layer::AnchorRight),
            Layer::LayerTop, 30);
        syncMenus();
        bar->show();
    }
    Background desktop;
    Glass top;
    Dock dock;
    // Tell the GTK portal about appearance changes in the running session.
    // Only manage the key under the private schema supplied by dana-session.
    void syncColorScheme() {
        const auto runtime = qEnvironmentVariable("XDG_RUNTIME_DIR");
        if (!live() || !QDir::isAbsolutePath(runtime) ||
            qEnvironmentVariable("DANA_DESKTOP_SESSION") != "1" ||
            qEnvironmentVariable("XDG_CURRENT_DESKTOP") != "DanaOS" ||
            qEnvironmentVariableIsSet("DANA_DEMO") || qEnvironmentVariableIsSet("GTK_THEME") ||
            !qEnvironmentVariable("GSETTINGS_SCHEMA_DIR").startsWith(runtime + "/dana-gtk."))
            return;
        auto cfg = prefs();
        const auto key = "publishedColorScheme";
        auto last = cfg.value(key).toString().toStdString();
        const bool enabled = cfg.value("autoWindowStyle", true).toBool() &&
                             !cfg.value("increaseContrast").toBool();
        const auto current = publishColorScheme(last, enabled, dark());
        if (current != last) {
            if (current.empty())
                cfg.remove(key);
            else
                cfg.setValue(key, QString::fromStdString(current));
        }
    }
    // Reattach the file monitor if an installation appears after login or
    // its underlying directory is replaced by a mount.
    void monitorInstallation() {
        auto watch = new QFileSystemWatcher(this);
        auto delay = new QTimer(this);
        auto process = new QProcess(this);
        delay->setSingleShot(true);
        delay->setInterval(750);
        connect(watch, &QFileSystemWatcher::directoryChanged, delay,
                [delay] { delay->start(); });
        const auto data = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
        const auto base = data + "/flatpak";
        auto monitor = new QTimer(this);
        connect(monitor, &QTimer::timeout, this,
                [base, watch, delay, previous = installStamp(base)]() mutable {
                    auto current = installStamp(base);
                    if (current == previous)
                        return;
                    previous = current;
                    if (!watch->directories().isEmpty())
                        watch->removePaths(watch->directories());
                    delay->start();
                });
        monitor->start(4000);
        connect(delay, &QTimer::timeout, this, [watch, delay, process, data, base] {
            if (process->state() != QProcess::NotRunning) {
                delay->start();
                return;
            }
            const QStringList wanted{base + "/exports/share/applications",
                                     "/usr/share/applications", data + "/applications"};
            for (const auto &dir : wanted)
                if (QFileInfo(dir).isDir() && !watch->directories().contains(dir))
                    watch->addPath(dir);
            if (prefs().value("autoWindowStyle", true).toBool() &&
                !prefs().value("increaseContrast").toBool())
                process->start("/usr/libexec/danaos/dana-flat-style", {"--sync"});
        });
        delay->start();
    }
    Shell(QSize size) {
        desktop.setObjectName("desktop");
        desktop.resize(size);
        desktop.tapped = [this] {
            dismiss();
            active = {};
            rebuild();
        };
        pin(&desktop,
            Layer::Anchors(Layer::AnchorTop | Layer::AnchorLeft | Layer::AnchorRight |
                           Layer::AnchorBottom),
            Layer::LayerBackground, -1);
        top.setObjectName("bar");
        top.setFixedSize(size.width(), 30);
        top.radius = 0;
        top.alpha = 28;
        strip = new QHBoxLayout(&top);
        strip->setContentsMargins(12, 0, 12, 0);
        strip->setSpacing(4);
        menu->setNativeMenuBar(false);
        menu->installEventFilter(this);
        menu->setStyleSheet(
            "QMenuBar{background:transparent;}QMenuBar::item{padding:4px "
            "9px;border-radius:6px;}QMenuBar::item:selected{background:rgba(30,104,190,42);}");
        strip->addWidget(menu);
        strip->addStretch();
        auto item = [this](QString mark, QString name, QString action) {
            auto b = button(mark, name);
            b->setStyleSheet(
                "QToolButton{font-weight:500;border:0;padding:4px "
                "7px;}QToolButton:hover{background:rgba(40,90,160,35);border-radius:7px;}");
            strip->addWidget(b);
            connect(b, &QToolButton::clicked, this, [this, action] { Toggle(action); });
            return b;
        };
        auto search = item("⌕", tr2("Search", "بحث"), "search");
        search->setStyleSheet("font-size:23px;padding:1px 7px;");
        search->setObjectName("menuSearch");
        search->setVisible(prefs().value("menuSearch", true).toBool());
        auto control = item("☷", tr2("Control Center", "مركز التحكم"), "control");
        control->setObjectName("menuControl");
        control->setVisible(prefs().value("menuControl", true).toBool());
        updateStatus(&top);
        clock = item("", tr2("Notifications", "الإشعارات"), "notifications");
        auto tick = [this] {
            auto settings = prefs();
            QString weather;
            if (QDateTime::currentSecsSinceEpoch() - settings.value("weatherAt", 0).toLongLong() < 3600)
                weather = settings.value("weatherReading").toString().left(28) + "   ";
            clock->setText(weather + RegionFormats().dateTime(QDateTime::currentDateTime(), true));
        };
        connect(&refresh, &QTimer::timeout, this, tick);
        refresh.start(15000);
        tick();
        pin(&top, Layer::Anchors(Layer::AnchorTop | Layer::AnchorLeft | Layer::AnchorRight),
            Layer::LayerTop, 30);
        pin(&dock, dock.edge, Layer::LayerTop, prefs().value("hideDock").toBool() ? 0 : 76,
            {0, 0, 0, 9});
        dock.configure();
        dock.reordered = [this] { QTimer::singleShot(0, this, [this] { updateTargets(); }); };
        dock.open = [this](QString name) { activate(name); };
        dock.bringForward = [this](QString app) {
            if (state["inhibited"].toBool(true))
                return;
            for (auto id : mru)
                for (auto raw : state["windows"].toArray()) {
                    auto w = raw.toObject();
                    if (w["app"].toString() == app && w["id"].toVariant().toUInt() == id &&
                        !w["parent"].toInt()) {
                        request("focus", id);
                        return;
                    }
                }
        };
        startMenus();
        bus.registerObject("/Shell", this, QDBusConnection::ExportScriptableSlots);
        if (bus.registerService("org.freedesktop.Notifications"))
            bus.registerObject("/org/freedesktop/Notifications", &notices,
                               QDBusConnection::ExportAllSlots | QDBusConnection::ExportAllSignals);
        menuRefresh.setSingleShot(true);
        menuRefresh.setInterval(90);
        connect(&menuRefresh, &QTimer::timeout, this, [this] {
            if (!state["inhibited"].toBool(true) && !appOwner.isEmpty()) {
                if (panelName == "menu" && Actions::holdsMenu(active, state))
                    menuRefresh.start(250);
                else
                    rebuild();
            }
        });
        notices.inhibited = [this] { return live() && state["inhibited"].toBool(true); };
        auto sessions = new QDBusServiceWatcher("org.danaos.Compat", bus,
                                                QDBusServiceWatcher::WatchForOwnerChange, this);
        connect(sessions, &QDBusServiceWatcher::serviceOwnerChanged, this,
                [this](const QString &, const QString &, const QString &owner) {
                    updateState({});
                    if (!owner.isEmpty()) {
                        auto request = QDBusMessage::createMethodCall(owner, "/Compat",
                                                                      "org.danaos.Compat", "Snapshot");
                        bus.callWithCallback(request, this, SLOT(updateState(QString)));
                    }
                });
        notices.banner = [this](Notice n, int) {
            if (panelName == "banner" && pendingBanner.id == n.id)
                dismiss();
            if (!panel && !prefs().value("quiet").toBool() &&
                prefs().value("showBanners", true).toBool()) {
                pendingBanner = n;
                Toggle("banner");
            }
        };
        notices.hide = [this](uint id) {
            if (panelName == "banner" && pendingBanner.id == id)
                dismiss();
        };
        bus.connect("org.danaos.Compat", "/Compat", "org.danaos.Compat", "Changed", this,
                    SLOT(updateState(QString)));
        bus.connect({}, "/Desktop", "org.danaos.Settings", "Changed", this, SLOT(updateTheme()));
        auto ask = QDBusMessage::createMethodCall("org.danaos.Compat", "/Compat", "org.danaos.Compat",
                                                  "Snapshot");
        bus.callWithCallback(ask, this, SLOT(updateState(QString)));
        rebuild();
        desktop.show();
        top.show();
        dock.show();
        if (live()) {
            syncColorScheme();
            monitorInstallation();
            auto adapt = [this] {
                if (panelName == "menu")
                    dismiss();
                auto primary = qApp->primaryScreen();
                if (!primary)
                    return;
                for (QWidget *w : QList<QWidget *>{&desktop, &top, &dock}) {
                    if (w->screen() != primary)
                        w->setScreen(primary);
                    if (!w->isVisible())
                        w->show();
                }
                for (auto screen : otherDisplays.keys()) {
                    if (screen == primary || !qApp->screens().contains(screen)) {
                        delete extraDocks.take(screen);
                        delete extraBars.take(screen);
                        delete otherDisplays.take(screen);
                    }
                }
                for (auto screen : qApp->screens()) {
                    if (screen == primary)
                        continue;
                    auto &wall = otherDisplays[screen];
                    if (!wall) {
                        wall = new Background;
                        wall->setObjectName("desktop");
                        wall->setScreen(screen);
                        wall->tapped = desktop.tapped;
                        pin(wall,
                            Layer::Anchors(Layer::AnchorTop | Layer::AnchorBottom | Layer::AnchorLeft |
                                           Layer::AnchorRight),
                            Layer::LayerBackground, -1);
                    }
                    wall->resize(screen->size());
                    wall->show();
                    if (!extraDocks.contains(screen))
                        addControls(screen);
                    extraBars[screen]->setFixedWidth(screen->size().width());
                }
                desktop.resize(primary->size());
                top.setFixedWidth(primary->size().width());
                dock.configure();
                dock.reordered();
            };
            auto track = [this, adapt](QScreen *screen) {
                connect(screen, &QScreen::geometryChanged, this, adapt);
                adapt();
            };
            for (auto screen : qApp->screens())
                track(screen);
            connect(qApp, &QGuiApplication::screenAdded, this, track);
            connect(qApp, &QGuiApplication::primaryScreenChanged, this, adapt);
            connect(qApp, &QGuiApplication::screenRemoved, this,
                    [this, adapt] { QTimer::singleShot(0, this, adapt); });
        }
    }
    void sessionAction(const QString &operation, const QString &title) {
        if (!live() || state["inhibited"].toBool(true) || qEnvironmentVariableIsSet("DANA_DEMO") ||
            qEnvironmentVariable("DANA_DESKTOP_SESSION") != "1")
            return;
        auto message = operation == "Suspend"
                           ? tr2("Lock the screen and suspend?", "قفل الشاشة وتعليق الجهاز؟")
                           : tr2("Save open documents first. Unsaved changes may be lost.",
                                 "احفظ المستندات المفتوحة أولاً. قد تفقد التغييرات غير المحفوظة.");
        sessionPrompt(title, message, operation);
    }
    void sessionPrompt(QString title, const QString &message, QString operation = {}) {
        if (state["inhibited"].toBool(true))
            return;
        dismiss();
        auto prompt = new Panel;
        panel = prompt;
        panelName = "session";
        prompt->setObjectName(panelName);
        prompt->dismiss = [this] { dismiss(); };
        prompt->alpha = 242;
        auto box = new QVBoxLayout(prompt);
        box->setContentsMargins(24, 20, 24, 20);
        box->setSpacing(12);
        title.remove(QChar(0x2026));
        box->addWidget(textLine(title, true));
        box->addWidget(textLine(message));
        auto row = new QHBoxLayout;
        box->addLayout(row);
        row->addStretch();
        auto cancel =
            new QPushButton(operation.isEmpty() ? tr2("Close", "إغلاق") : tr2("Cancel", "إلغاء"));
        row->addWidget(cancel);
        connect(cancel, &QPushButton::clicked, prompt, [this] { dismiss(); });
        if (!operation.isEmpty()) {
            auto accept = new QPushButton(title);
            row->addWidget(accept);
            connect(accept, &QPushButton::clicked, prompt, [this, prompt, operation, title] {
                if (panel != prompt || state["inhibited"].toBool(true))
                    return;
                dismiss();
                performSessionAction(operation, title);
            });
        }
        if (auto screen = QGuiApplication::screenAt(QCursor::pos()))
            prompt->setScreen(screen);
        int width = qMin(416, prompt->screen()->size().width() - 24);
        prompt->setFixedSize(width, qMax(166, box->heightForWidth(width)));
        pin(prompt, {}, Layer::LayerOverlay, -1, {}, true);
        prompt->show();
        cancel->setFocus();
    }
    void performSessionAction(const QString &operation, const QString &title) {
        if (operation == "Suspend" && QProcess::execute("/usr/bin/dana-lock", {"-f"}) != 0) {
            sessionPrompt(title, tr2("Lock failed. Sleep cancelled.", "تعذر القفل. أُلغي التعليق."));
            return;
        }
        bool logout = operation == "Terminate";
        auto msg = QDBusMessage::createMethodCall(
            "org.freedesktop.login1",
            logout ? "/org/freedesktop/login1/session/self" : "/org/freedesktop/login1",
            logout ? "org.freedesktop.login1.Session" : "org.freedesktop.login1.Manager", operation);
        if (!logout)
            msg << true;
        msg.setInteractiveAuthorizationAllowed(true);
        auto call =
            new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(msg, 120000), this);
        connect(call, &QDBusPendingCallWatcher::finished, this, [this, call, title] {
            QDBusPendingReply<> result = *call;
            call->deleteLater();
            if (result.isError())
                sessionPrompt(title, result.error().message());
        });
    }
    void runCommand(QJsonObject target, QString name, int retries = 10) {
        // The menu layer releases its exclusive focus asynchronously.
        if (state["inhibited"].toBool(true) || panel || target.isEmpty())
            return;
        for (auto row : state["windows"].toArray()) {
            const auto w = row.toObject();
            if (!w["active"].toBool())
                continue;
            for (auto key : {"id", "pid", "menuPid", "app", "xid"})
                if (w.value(key) != target.value(key))
                    return;
            if (w["minimized"].toBool())
                return;
            auto msg = QDBusMessage::createMethodCall("org.danaos.Compat", "/Compat",
                                                      "org.danaos.Compat", "MenuAction");
            msg << w["id"].toVariant().toUInt() << name;
            bus.asyncCall(msg);
            return;
        }
        if (retries > 0)
            QTimer::singleShot(
                18, this, [this, target, name, retries] { runCommand(target, name, retries - 1); });
    }
    void request(QString op, uint id) {
        auto m = QDBusMessage::createMethodCall("org.danaos.Compat", "/Compat", "org.danaos.Compat",
                                                "Request");
        m << op << id;
        bus.asyncCall(m);
    }
    void activate(QString name, QString arg = {}) {
        dismiss();
        if (name == "folder") {
            name = "Delver";
            arg = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
        }
        if (name == "Trash") {
            name = "Delver";
            arg =
                QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/Trash/files";
            if (!QFileInfo::exists(arg))
                QDir().mkpath(arg);
        }
        if (!names.contains(name))
            return;
        if (arg.isEmpty()) {
            if (hidden.contains(appId(name))) {
                for (auto id : hidden.take(appId(name)))
                    request("focus", id);
                return;
            }
            for (uint id : mru)
                for (auto item : state["windows"].toArray()) {
                    auto v = item.toObject();
                    if (uint(v["id"].toInt()) == id && v["app"] == appId(name) &&
                        !v["parent"].toInt()) {
                        request("focus", id);
                        return;
                    }
                }
        }
        if (recent == name && arg.isEmpty())
            return;
        recent = name;
        QTimer::singleShot(600, this, [this] { recent.clear(); });
        QStringList args;
        if (!arg.isEmpty())
            args << arg;
        QProcess::startDetached(QCoreApplication::applicationDirPath() + "/" + executable(name), args);
    }
    void rebuild() {
        focusImport();
        if (!appOwner.isEmpty())
            bus.disconnect(appOwner, watchedPath, watchedInterface, watchedEvent, this,
                           SLOT(actionsChanged()));
        appOwner.clear();
        menuWindow.clear();
        menuRefresh.stop();
        if (panelName == "menu")
            dismiss();
        // Replace all actions during one paint cycle. Clear the translucent
        // parent too, including the area formerly occupied by a longer title.
        menu->setUpdatesEnabled(false);
        for (auto bar : extraBars)
            bar->setUpdatesEnabled(false);
        auto resume = qScopeGuard([this] {
            syncMenus();
            menu->setUpdatesEnabled(true);
            top.update();
            for (auto bar : extraBars) {
                bar->setUpdatesEnabled(true);
                bar->update();
            }
        });
        for (auto m : menus)
            m->deleteLater();
        menus.clear();
        menu->clear();
        auto section = [this](QString text) {
            auto m = menu->addMenu(text);
            menus << m;
            return m;
        };
        QMenu *help = nullptr;
        auto finish = qScopeGuard([&] {
            if (!help)
                help = section(tr2("Help", "مساعدة"));
            help->setProperty("commandSearch", true);
            if (!help->isEmpty())
                help->addSeparator();
            help->addAction(tr2("System Settings…", "إعدادات النظام…"), this,
                            [this] { activate("Settings"); });
            help->addAction(tr2("About DanaOS", "حول دانة"), this,
                            [this] { activate("Settings", "system"); });
        });
        auto start = section(tr2("DanaOS", "دانة"));
        start->setIcon(statusGlyph("system"));
        start->addAction(tr2("About DanaOS", "حول دانة"), this,
                         [this] { activate("Settings", "system"); });
        start->addSeparator();
        start->addAction(tr2("System Settings…", "إعدادات النظام…"), this,
                         [this] { activate("Settings"); });
        start->addAction(tr2("Apps", "التطبيقات"), this, [this] { activate("Apps"); });
        start->addAction(tr2("Disk Utility", "أداة الأقراص"), this, [this] { activate("Disks"); });
        start->addAction(tr2("Search", "بحث"), this, [this] { Toggle("search"); });
        start->addAction(tr2("App groups", "مجموعات التطبيقات"), this, [this] { Toggle("groups"); });
        start->addAction(tr2("Workspaces", "مساحات العمل"), this, [this] { Toggle("overview"); });
        start->addSeparator();
        start->addAction(tr2("Lock Screen", "قفل الشاشة") + "\t⌘L", this,
                         [] { QProcess::startDetached("dana-lock", {}); });
        if (qEnvironmentVariable("DANA_DESKTOP_SESSION") == "1" &&
            !qEnvironmentVariableIsSet("DANA_DEMO")) {
            auto power = [=, this](QString op, QString title) {
                start->addAction(title, this, [this, op, title] { sessionAction(op, title); });
            };
            power("Suspend", tr2("Sleep…", "تعليق…"));
            power("Terminate", tr2("Log Out…", "تسجيل الخروج…"));
            power("Reboot", tr2("Restart…", "إعادة التشغيل…"));
            power("PowerOff", tr2("Shut Down…", "إيقاف التشغيل…"));
        }
        auto key = active["app"].toString();
        auto title = key.section('.', -1);
        if (key == "firefox-esr" || key == "firefox")
            title = "Firefox";
        if (key == "chromium")
            title = "Chromium";
        if (key == "electron")
            title = "Electron";
        if (key == "org.kde.kcalc")
            title = "KCalc";
        if (key == "org.kde.kwrite")
            title = "KWrite";
        if (key == "org.gnome.clocks")
            title = "Clocks";
        auto labelName = key.isEmpty()                                  ? human("Delver")
                         : key == appId(title) && names.contains(title) ? human(title)
                                                                        : appTitle(key, title);
        labelName = menu->fontMetrics().elidedText(labelName, Qt::ElideRight, 196);
        labelName.replace("&", "&&");
        auto app = section(labelName);
        auto appFont = menu->font();
        appFont.setWeight(QFont::DemiBold);
        app->menuAction()->setFont(appFont);
        auto font = app->menuAction()->font();
        font.setBold(true);
        app->menuAction()->setFont(font);
        if (key.isEmpty()) {
            app->addAction(tr2("Home", "المجلد الرئيسي"), this, [this] { activate("Delver"); });
            auto f = section(tr2("File", "ملف"));
            f->addAction(tr2("New Window", "نافذة جديدة"), this,
                         [this] { activate("Delver", QDir::homePath()); });
            auto g = section(tr2("Go", "الانتقال"));
            for (auto dir : {QStandardPaths::DesktopLocation, QStandardPaths::DocumentsLocation,
                             QStandardPaths::DownloadLocation})
                g->addAction(places.title(Place::writableLocation(dir)), this, [this, dir] {
                    activate("Delver", QStandardPaths::writableLocation(dir));
                });
            return;
        }
        uint id = active["id"].toInt();
        auto hiding = [&] {
            if (!app->isEmpty())
                app->addSeparator();
            app->addAction(tr2("Hide ", "إخفاء ") + labelName + "\t⌘H", this,
                           [this] { Toggle("hide"); });
            app->addAction(tr2("Hide Others", "إخفاء الآخرين") + "\t⌥⌘H", this,
                           [this] { Toggle("hideOthers"); });
            auto show = app->addAction(tr2("Show All", "إظهار الكل"), this, [this] {
                auto apps = hidden;
                hidden.clear();
                for (auto ids : apps)
                    for (auto window : ids)
                        request("focus", window);
            });
            show->setEnabled(!hidden.isEmpty());
        };
        auto fallback = [&] {
            auto win = section(tr2("Window", "نافذة"));
            win->addAction(tr2("Minimize", "تصغير") + "\t⌘M", this,
                           [this, id] { request("minimize", id); });
            auto zoom = win->addAction(active["tiled"].toBool() ? tr2("Restore Size", "استعادة الحجم")
                                                                : tr2("Zoom", "تكبير النافذة"),
                                       this, [this, id] { request("zoom", id); });
            zoom->setEnabled(!active["fullscreen"].toBool());
            win->addAction((active["fullscreen"].toBool() ? tr2("Exit Full Screen", "مغادرة ملء الشاشة")
                                                          : tr2("Enter Full Screen", "ملء الشاشة")) +
                               "\t⌃⌘F",
                           this, [this, id] { request("full", id); });
            win->addSeparator();
            win->addAction(tr2("Close Window", "إغلاق النافذة") + "\tAlt+F4", this,
                           [this, id] { request("close", id); });
        };
        const uint pid = active["pid"].toVariant().toUInt();
        if (!names.contains(title) || key != appId(title)) {
            bool window = false;
            if (!imported.isEmpty()) {
                for (auto raw : imported) {
                    auto item = raw.toObject();
                    auto label = commandLabel(item["label"].toString());
                    if (!item.contains("children")) {
                        addImported(app, {item});
                        continue;
                    }
                    if (label.isEmpty())
                        continue;
                    bool isHelp = label.compare("Help", Qt::CaseInsensitive) == 0 || label == "مساعدة";
                    bool isWindow =
                        label.compare("Window", Qt::CaseInsensitive) == 0 || label == "نافذة";
                    window |= isWindow;
                    auto group = label.compare(title, Qt::CaseInsensitive) == 0
                                     ? app
                                     : section(label.replace("&", "&&"));
                    if (isHelp)
                        help = group;
                    group->setEnabled(item["enabled"].toBool());
                    addImported(group, item["children"].toArray());
                }
                hiding();
                if (!window) {
                    fallback();
                    if (help) {
                        menu->removeAction(help->menuAction());
                        menu->addMenu(help);
                    }
                }
                return;
            }
            // Exported menus take precedence. Only known applications have
            // shortcut-based sections. Never accept a shortcut from a client.
            auto kind = Commands::kind(key.toStdString());
            QHash<QString, QMenu *> groups{{"App", app}};
            for (const auto &entry : Commands::actions) {
                if (!(kind & entry.apps))
                    continue;
                auto group = QString::fromLatin1(entry.group);
                if (!groups.contains(group))
                    groups[group] = section(commandLabel(group));
                if (group == "Help")
                    help = groups[group];
                auto label = tr2(entry.label, entry.arabic) + "\t" + entry.shortcut;
                auto action = groups[group]->addAction(
                    label, this, [this, target = active, name = QString(entry.name)] {
                        QTimer::singleShot(120, this,
                                           [this, target, name] { runCommand(target, name); });
                    });
                action->setProperty("commandSymbol", QString::fromLatin1(entry.name));
            }
            const auto external = Actions::query(bus, key, pid);
            if (!external.owner.isEmpty()) {
                watchMenu(external.owner, external.path, "org.gtk.Actions", "Changed");
                for (const auto &name : external.enabled.mid(0, 24)) {
                    auto label = QString(name).replace('-', ' ');
                    label[0] = label[0].toUpper();
                    app->addAction(commandLabel(label), this,
                                   [this, id, key, pid, name, owner = external.owner] {
                                       if (state["inhibited"].toBool(true) ||
                                           active["id"].toVariant().toUInt() != id ||
                                           active["app"].toString() != key || owner != appOwner)
                                           return;
                                       Actions::invoke(bus, key, pid, owner, name);
                                   });
                }
            }
            hiding();
            fallback();
            if (help) {
                menu->removeAction(help->menuAction());
                menu->addMenu(help);
            }
            return;
        }
        hiding();
        auto owner = Actions::verified(bus, key, pid);
        if (owner.isEmpty()) {
            fallback();
            return;
        }
        watchMenu(owner, "/App", "org.danaos.Application", "MenuChanged");
        auto msg = QDBusMessage::createMethodCall(owner, "/App", "org.danaos.Application", "Menu");
        auto result = bus.call(msg, QDBus::Block, 180);
        auto data = QJsonDocument::fromJson(result.arguments().value(0).toString().toUtf8()).object();
        if (data.isEmpty()) {
            fallback();
            return;
        }
        menuWindow = data["window"].toString();
        QMap<QString, QMenu *> groups;
        groups["App"] = app;
        for (auto group : QStringList{"File", "Edit", "View", "Go", "Window"}) {
            for (auto node : data["actions"].toArray())
                if (node.toObject()["group"] == group) {
                    auto m = section(group == "File"   ? tr2("File", "ملف")
                                     : group == "Edit" ? tr2("Edit", "تحرير")
                                     : group == "View" ? tr2("View", "عرض")
                                     : group == "Go"   ? tr2("Go", "انتقال")
                                                       : tr2("Window", "نافذة"));
                    groups[group] = m;
                    break;
                }
        }
        for (auto node : data["actions"].toArray()) {
            auto a = node.toObject();
            auto g = groups.value(a["group"].toString());
            if (!g)
                continue;
            auto op = a["id"].toString();
            QString caption = a["label"].toString();
            if (!a["key"].toString().isEmpty())
                caption += "\t" + a["key"]
                                      .toString()
                                      .replace("Ctrl+", "⌃")
                                      .replace("Shift+", "⇧")
                                      .replace("Alt+", "⌥")
                                      .replace("Meta+", "⌘");
            auto action = g->addAction(caption, this, [this, id, op, owner, window = menuWindow] {
                if (active["id"].toVariant().toUInt() != id || window != menuWindow ||
                    owner != appOwner || state["inhibited"].toBool(true) ||
                    Actions::verified(bus, active["app"].toString(),
                                      active["pid"].toVariant().toUInt()) != owner)
                    return;
                auto m =
                    QDBusMessage::createMethodCall(owner, "/App", "org.danaos.Application", "Invoke");
                m << window << op;
                bus.asyncCall(m);
            });
            action->setEnabled(a["enabled"].toBool());
        }
    }
    void dismiss() {
        if (panel) {
            panel->hide();
            panel->deleteLater();
            panel = nullptr;
        }
        panelName.clear();
    }
    void makeSearch(QVBoxLayout *box) {
        auto field = new QLineEdit;
        field->setObjectName("query");
        field->setPlaceholderText(
            tr2("Search apps, files, or calculate", "ابحث عن ملفات أو برامج أو احسب"));
        field->setStyleSheet("font-size:24px;border:0;background:transparent;padding:8px;");
        box->addWidget(field);
        auto list = new QListWidget;
        list->setStyleSheet(
            "QListWidget{background:transparent;}QListWidget::item{height:43px;padding-left:10px;}");
        list->setIconSize({30, 30});
        box->addWidget(list);
        const bool includeFiles = prefs().value("searchFiles", true).toBool();
        const bool includeApps = prefs().value("searchApps", true).toBool();
        const bool calculate = prefs().value("searchMath", true).toBool();
        auto update = [this, field, list, includeFiles, includeApps, calculate] {
            auto s = field->text().trimmed();
            list->clear();
            auto add = [list](QIcon icon, QString label, QString type, QString value) {
                auto i = new QListWidgetItem(icon, label, list);
                i->setData(Qt::UserRole, type);
                i->setData(Qt::UserRole + 1, value);
            };
            if (auto v = calculate ? Dana::Calculator::solve(s.toStdString()) : std::nullopt) {
                auto n = RegionFormats().numbers.toString(*v, 'g', 14);
                add(glyph("Notes"), "=  " + n + "     " + tr2("Copy", "نسخ"), "copy", n);
            }
            if (includeApps) {
                for (auto name : names)
                    if (name.contains(s, Qt::CaseInsensitive) ||
                        human(name).contains(s, Qt::CaseInsensitive) ||
                        (name == "Apps" && (name.contains(s, Qt::CaseInsensitive) ||
                                            QStringLiteral("التطبيقات").contains(s))))
                        add(glyph(name), human(name), "app", name);
                for (auto i = programs.cbegin(); i != programs.cend() && list->count() < 16; ++i) {
                    auto title = appTitle(i.key(), i->name, i->arabic);
                    if ((title + " " + i->name + " " + i->arabic + " " + i.key())
                            .contains(s, Qt::CaseInsensitive)) {
                        auto icon = externalIcon(i.key(), QIcon::fromTheme(i->icon));
                        add(icon.isNull() ? glyph("Software") : icon, title, "desktop", i->path);
                    }
                }
            }
            if (includeFiles && !s.isEmpty())
                for (const auto &path : std::as_const(index)) {
                    QFileInfo info(path);
                    auto name = places.places.contains(path) ? places.title(path) : info.fileName();
                    if ((name + " " + info.fileName()).contains(s, Qt::CaseInsensitive)) {
                        add(glyph(info.isDir() ? "folder" : "file"), name, "file", path);
                        if (list->count() >= 30)
                            break;
                    }
                }
            list->setCurrentRow(0);
            if (panel && panelName == "search")
                panel->setFixedHeight(116 + qBound(1, list->count(), 7) * 43);
        };
        connect(field, &QLineEdit::textChanged, list, update);
        auto use = [this, list] {
            auto i = list->currentItem();
            if (!i)
                return;
            auto type = i->data(Qt::UserRole).toString(), value = i->data(Qt::UserRole + 1).toString();
            dismiss();
            if (type == "copy")
                QApplication::clipboard()->setText(value);
            else if (type == "app")
                activate(value);
            else if (type == "desktop") {
                if (!launchStyledEntry(value)) {
                    QProcess process;
                    auto lang = launchLanguages(QFileInfo(value).fileName());
                    if (!lang.isEmpty()) {
                        auto env = QProcessEnvironment::systemEnvironment();
                        env.insert("LANGUAGE", lang);
                        auto locale = messageLocale(lang);
                        if (!locale.isEmpty()) {
                            env.remove("LC_ALL");
                            env.insert("LC_MESSAGES", locale);
                            env.insert("LANG", locale);
                        }
                        process.setProcessEnvironment(env);
                    }
                    process.setProgram("gio");
                    process.setArguments({"launch", value});
                    process.startDetached();
                }
            } else if (QFileInfo(value).isDir())
                activate("Delver", value);
            else
                QDesktopServices::openUrl(QUrl::fromLocalFile(value));
        };
        connect(field, &QLineEdit::returnPressed, list, use);
        connect(list, &QListWidget::itemClicked, list, [use](auto) { use(); });
        connect(list, &QListWidget::itemActivated, list, [use](auto) { use(); });
        for (auto key : {Qt::Key_Up, Qt::Key_Down}) {
            auto sc = new QShortcut(QKeySequence(key), field);
            connect(sc, &QShortcut::activated, list, [list, key] {
                list->setCurrentRow(
                    qBound(0, list->currentRow() + (key == Qt::Key_Down ? 1 : -1), list->count() - 1));
            });
        }
        auto esc = new QShortcut(QKeySequence(Qt::Key_Escape), panel);
        connect(esc, &QShortcut::activated, list, [this, field] {
            if (field->text().isEmpty())
                dismiss();
            else
                field->clear();
        });
        auto worker = new QFutureWatcher<QPair<QStringList, Programs>>(panel);
        connect(worker, &QFutureWatcherBase::finished, list, [this, worker, update] {
            auto res = worker->result();
            index = res.first;
            programs = res.second;
            update();
        });
        worker->setFuture(QtConcurrent::run([includeFiles, includeApps] {
            QStringList found;
            Programs apps;
            QSet<QString> seen;
            if (includeApps)
                for (auto root :
                     QStandardPaths::standardLocations(QStandardPaths::ApplicationsLocation)) {
                    QDir dir(root);
                    for (auto file : dir.entryList({"*.desktop"}, QDir::Files | QDir::Readable)) {
                        if (file.startsWith("org.danaos.") || file == "local.dana.Apps.desktop")
                            continue;
                        if (seen.contains(file))
                            continue;
                        seen.insert(file);
                        QSettings f(dir.filePath(file), QSettings::IniFormat);
                        f.beginGroup("Desktop Entry");
                        if (!f.value("NoDisplay").toBool() && !f.value("Hidden").toBool() &&
                            f.value("Type") == "Application" && !f.value("Name").toString().isEmpty())
                            apps.insert(file, Program{dir.filePath(file), f.value("Name").toString(),
                                                      f.value("Name[ar]").toString(),
                                                      f.value("Icon").toString()});
                    }
                }
            if (includeFiles) {
                for (const auto &entry : folders) {
                    auto path = QDir::cleanPath(Place::writableLocation(entry.type));
                    if (path != QDir::homePath() && path != "/" && QFileInfo(path).isDir() &&
                        !found.contains(path))
                        found << path;
                }
                for (auto place : {QStandardPaths::DocumentsLocation, QStandardPaths::DownloadLocation,
                                   QStandardPaths::DesktopLocation}) {
                    auto path = QStandardPaths::writableLocation(place);
                    if (path.isEmpty() || path == QDir::homePath())
                        continue;
                    QDirIterator it(path,
                                    QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Readable |
                                        QDir::NoSymLinks,
                                    QDirIterator::Subdirectories);
                    while (found.size() < 10000 && it.hasNext())
                        found << it.next();
                }
            }
            return qMakePair(found, apps);
        }));
        update();
        field->setFocus();
    }
    void controls(QVBoxLayout *box) {
        auto grid = new QGridLayout;
        grid->setSpacing(10);
        box->addLayout(grid);
        auto tile = [=](QString title, int i) {
            auto b = new QPushButton(title);
            b->setCheckable(true);
            b->setMinimumHeight(68);
            b->setStyleSheet(
                "QPushButton{border-radius:17px;text-align:left;padding:0 "
                "16px;background:rgba(122,151,176,40);font-weight:600;}QPushButton:checked{background:#"
                "197eee;color:white;}QPushButton:disabled{color:#778590;}");
            grid->addWidget(b, i / 2, i % 2);
            return b;
        };
        auto wifi = tile("Wi-Fi", 0), bt = tile("Bluetooth", 1);
        auto radio = [&](QPushButton *b, QString cmd, QStringList args, QString response,
                         QStringList enable, QStringList disable) {
            b->setEnabled(false);
            auto read = [=] {
                systemQuery(b, cmd, args, [=](QString text, bool ok) {
                    b->setEnabled(ok);
                    b->setChecked(ok && text.contains(response, Qt::CaseInsensitive));
                    b->setToolTip(ok ? text : tr2("Service unavailable", "الخدمة غير متاحة"));
                });
            };
            read();
            connect(b, &QPushButton::clicked, b, [=](bool on) {
                b->setEnabled(false);
                systemQuery(b, cmd, on ? enable : disable, [read](QString, bool) { read(); });
            });
        };
        radio(wifi, "nmcli", {"radio", "wifi"}, "enabled", {"radio", "wifi", "on"},
              {"radio", "wifi", "off"});
        radio(bt, "bluetoothctl", {"show"}, "Powered: yes", {"power", "on"}, {"power", "off"});
        for (auto k : QStringList{"quiet", "dark"}) {
            auto b = tile(k == "quiet" ? tr2("Do Not Disturb", "عدم الإزعاج")
                                       : tr2("Dark appearance", "المظهر الداكن"),
                          k == "quiet" ? 2 : 3);
            b->setChecked(prefs().value(k).toBool());
            connect(b, &QPushButton::clicked, b, [k](bool on) {
                auto p = prefs();
                p.setValue(k, on);
                p.sync();
                notifySettings();
            });
        }
        for (bool vol : {false, true}) {
            auto label = textLine(vol ? tr2("Sound", "الصوت") : tr2("Display", "الشاشة"), true);
            box->addWidget(label);
            auto slider = new QSlider(Qt::Horizontal);
            slider->setAccessibleName(label->text());
            slider->setRange(0, 100);
            slider->setEnabled(false);
            box->addWidget(slider);
            QString cmd = vol ? "wpctl" : "brightnessctl";
            auto read = [=] {
                systemQuery(
                    slider, cmd,
                    vol ? QStringList{"get-volume", "@DEFAULT_AUDIO_SINK@"} : QStringList{"-m"},
                    [=](QString result, bool ok) {
                        auto r =
                            QRegularExpression(vol ? "Volume: ([0-9.]+)" : "([0-9]+)%").match(result);
                        if (ok && r.hasMatch()) {
                            slider->setEnabled(true);
                            slider->setValue(qRound(r.captured(1).toDouble() * (vol ? 100 : 1)));
                        } else {
                            slider->setEnabled(false);
                            label->setText(tr2("Service unavailable", "الخدمة غير متاحة"));
                        }
                    });
            };
            read();
            connect(slider, &QSlider::sliderReleased, slider, [=] {
                auto pct = QString::number(slider->value()) + "%";
                systemQuery(slider, cmd,
                            vol ? QStringList{"set-volume", "@DEFAULT_AUDIO_SINK@", pct}
                                : QStringList{"set", pct},
                            [read](QString, bool) { read(); });
            });
        }
        auto bottom = new QHBoxLayout;
        box->addLayout(bottom);
        auto settings = new QPushButton(tr2("Settings", "الإعدادات"));
        auto lock = new QPushButton(tr2("Lock", "قفل"));
        bottom->addWidget(settings);
        bottom->addStretch();
        bottom->addWidget(lock);
        connect(settings, &QPushButton::clicked, panel, [this] { activate("Settings"); });
        connect(lock, &QPushButton::clicked, panel, [this] {
            dismiss();
            QProcess::startDetached("dana-lock", {});
        });
    }
    void notifications(QVBoxLayout *box, bool single) {
        if (!single) {
            auto cal = new QCalendarWidget;
            RegionFormats().configureCalendar(*cal, QDate::currentDate());
            cal->setMaximumHeight(266);
            box->addWidget(cal);
            box->addWidget(textLine(tr2("Notifications", "الإشعارات"), true));
        }
        for (auto n : single ? QList<Notice>{pendingBanner} : notices.history.mid(0, 4)) {
            auto card = new QFrame;
            card->setStyleSheet("QFrame#card{background:rgba(145,165,190,30);border-radius:14px;}");
            card->setObjectName("card");
            auto v = new QVBoxLayout(card);
            v->addWidget(textLine(appTitle(n.app, n.app) + "   " + n.title, true));
            v->addWidget(textLine(n.body.left(100)));
            box->addWidget(card);
            for (int i = 0; i + 1 < n.actions.size() && i < 4; i += 2) {
                auto b = new QPushButton(n.actions[i + 1]);
                v->addWidget(b);
                connect(b, &QPushButton::clicked, b, [this, n, i] {
                    notices.activate(n.id, n.actions[i]);
                    dismiss();
                });
            }
        }
        if (!single) {
            box->addStretch();
            auto clear = new QPushButton(tr2("Clear All", "مسح الكل"));
            box->addWidget(clear);
            connect(clear, &QPushButton::clicked, panel, [this] {
                notices.clear();
                dismiss();
            });
        }
    }
    void groups(QVBoxLayout *box) {
        box->addWidget(textLine(tr2("Recent app groups", "مجموعات التطبيقات الأخيرة"), true));
        auto list = new QListWidget;
        list->setIconSize({36, 36});
        box->addWidget(list);
        QHash<QString, QList<uint>> groups;
        QStringList keys;
        for (auto id : mru)
            for (auto raw : state["windows"].toArray()) {
                auto v = raw.toObject();
                if (uint(v["id"].toInt()) != id || v["parent"].toInt())
                    continue;
                auto app = v["app"].toString();
                if (!groups.contains(app))
                    keys << app;
                groups[app] << id;
            }
        for (const auto &app : keys) {
            auto name = app.section('.', -1);
            auto item = new QListWidgetItem(glyph(name),
                                            (names.contains(name) ? human(name) : appTitle(app, app)) +
                                                "   ·   " + QString::number(groups.value(app).size()),
                                            list);
            item->setData(Qt::UserRole, app);
        }
        list->setCurrentRow(keys.size() > 1 ? 1 : 0);
        auto activateGroup = [this, groups, list](bool isolate) {
            if (!list->currentItem())
                return;
            auto selected = list->currentItem()->data(Qt::UserRole).toString();
            if (isolate)
                for (auto raw : state["windows"].toArray()) {
                    auto v = raw.toObject();
                    if (v["parent"].toInt() || v["app"].toString() == selected ||
                        v["minimized"].toBool())
                        continue;
                    uint id = v["id"].toInt();
                    if (!staged.contains(id))
                        staged << id;
                    request("minimize", id);
                }
            auto ids = groups.value(selected);
            for (auto i = ids.crbegin(); i != ids.crend(); ++i) {
                staged.removeAll(*i);
                request("focus", *i);
            }
            dismiss();
        };
        connect(list, &QListWidget::itemActivated, panel,
                [activateGroup](auto) { activateGroup(false); });
        auto buttons = new QHBoxLayout;
        box->addLayout(buttons);
        auto solo = new QPushButton(tr2("Show only this group", "عرض هذه المجموعة فقط"));
        auto restore = new QPushButton(tr2("Restore other windows", "استعادة بقية النوافذ"));
        buttons->addWidget(solo);
        buttons->addWidget(restore);
        restore->setEnabled(!staged.isEmpty());
        connect(solo, &QPushButton::clicked, panel, [activateGroup] { activateGroup(true); });
        connect(restore, &QPushButton::clicked, panel, [this] {
            for (auto id : staged)
                request("focus", id);
            staged.clear();
            dismiss();
        });
    }
    void spaces(QVBoxLayout *box) {
        auto line = new QHBoxLayout;
        box->addLayout(line);
        int count = qMax(1, state["count"].toInt());
        for (int i = 0; i < count; i++) {
            auto b = new QPushButton(tr2("Desktop ", "مكتب ") + QString::number(i + 1));
            b->setCheckable(true);
            b->setChecked(i == state["workspace"].toInt());
            line->addWidget(b);
            connect(b, &QPushButton::clicked, panel, [this, i] {
                request("workspace", i);
                dismiss();
            });
        }
        auto add = new QPushButton("+");
        line->addWidget(add);
        add->setEnabled(count < 16);
        connect(add, &QPushButton::clicked, panel, [=, this] {
            request("count", count + 1);
            dismiss();
        });
        for (auto item : state["windows"].toArray()) {
            auto v = item.toObject();
            auto b = new QPushButton(glyph(v["app"].toString().section('.', -1)),
                                     appTitle(v["app"].toString(), v["app"].toString()), panel);
            box->addWidget(b);
            connect(b, &QPushButton::clicked, panel, [this, v] {
                request("focus", v["id"].toInt());
                dismiss();
            });
        }
        box->addStretch();
    }
    void snapshot(QString file, QString scene) {
        qApp->processEvents();
        QImage image(desktop.size(), QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::transparent);
        QPainter p(&image);
        desktop.render(&p);
        top.render(&p);
        dock.render(&p, dock.position(desktop.size()));
        auto draw = [&](QWidget *w, QPoint pos) {
            w->show();
            w->activateWindow();
            qApp->processEvents();
            p.setPen(Qt::NoPen);
            for (int i = 24; i > 0; i--) {
                p.setBrush(QColor(19, 27, 45, i < 13 ? 4 : 1));
                p.drawRoundedRect(QRect(pos + QPoint(0, 10), w->size()).adjusted(-i, -i, i, i), 20 + i,
                                  20 + i);
            }
            w->render(&p, pos);
        };
        if (scene == "desktop") {
            dock.running = {"Notes", "Delver"};
            dock.render(&p, dock.position(desktop.size()));
            std::unique_ptr<Frame> f(files(QDir::homePath())), n(note({}));
            draw(f.get(), {desktop.width() / 10, desktop.height() / 5});
            draw(n.get(), {desktop.width() / 2 + 65, desktop.height() / 5});
            menu->clear();
            auto start = menu->addMenu("◒");
            Q_UNUSED(start);
            auto program = menu->addMenu("DanaNotes");
            auto ft = program->menuAction()->font();
            ft.setBold(true);
            program->menuAction()->setFont(ft);
            QMap<QString, QMenu *> tabs;
            for (auto group : QStringList{"File", "Edit", "Window"})
                tabs[group] = menu->addMenu(group);
            for (auto item : n->commands)
                if (auto g = tabs.value(item->data().toString()))
                    g->addAction(item);
            qApp->processEvents();
            desktop.render(&p, QPoint(), QRegion(0, 0, desktop.width(), 30));
            top.render(&p);
        } else if (scene == "menu") {
            showMenu(menu, menu->actions().first());
            qApp->processEvents();
            if (panel)
                panel->render(&p);
            dismiss();
        } else if (scene != "wallpaper") {
            Toggle(scene);
            if (panel) {
                if (scene == "search")
                    panel->findChild<QLineEdit *>()->setText("7*(8+4)");
                draw(panel, scene == "search" ? QPoint((desktop.width() - panel->width()) / 2, 190)
                                              : QPoint(desktop.width() - panel->width() - 18, 42));
            }
        }
        p.end();
        if (!image.save(file))
            qFatal("Snapshot failed");
    }
  public slots:
    void actionsChanged() {
        if (!appOwner.isEmpty() && !state["inhibited"].toBool(true))
            menuRefresh.start();
    }
    void updateTheme() {
        applyTheme();
        syncColorScheme();
        updateStatus(&top);
        for (auto b : extraBars)
            updateStatus(b);
        for (auto key : {"menuSearch", "menuControl"})
            if (auto btn = top.findChild<QToolButton *>(key))
                btn->setVisible(prefs().value(key, true).toBool());
        QMetaObject::invokeMethod(&refresh, "timeout", Qt::QueuedConnection);
        for (auto d : extraDocks)
            d->configure();
        if (dock.reordered)
            dock.reordered();
        dock.configure();
        for (auto wall : otherDisplays) {
            wall->pix = {};
            wall->update();
        }
        desktop.pix = {};
        desktop.update();
        rebuild();
    }
    void updateState(QString data) {
        state = QJsonDocument::fromJson(data.toUtf8()).object();
        if (live() && state["inhibited"].toBool(true)) {
            pendingBanner = {};
            dismiss();
        }
        dock.running.clear();
        QJsonObject next;
        for (auto raw : state["windows"].toArray()) {
            auto v = raw.toObject();
            dock.running.insert(v["app"].toString().section('.', -1));
            if (v["active"].toBool())
                next = v;
        }
        auto onScreen = state["inhibited"].toBool(true) ? QJsonArray{} : state["windows"].toArray();
        dock.syncExternal(onScreen);
        dock.update();
        for (auto d : extraDocks) {
            d->syncExternal(onScreen);
            d->running = dock.running;
            d->update();
        }
        QSet<uint> valid;
        for (auto entry : state["windows"].toArray())
            valid.insert(entry.toObject()["id"].toInt());
        staged.removeIf([&](uint id) { return !valid.contains(id); });
        targets.removeIf([&](auto pair) { return !valid.contains(pair.key()); });
        updateTargets();
        mru.removeIf([&](uint id) { return !valid.contains(id); });
        for (uint id : valid)
            if (!mru.contains(id))
                mru.append(id);
        if (next.contains("id")) {
            uint id = next["id"].toInt();
            mru.removeAll(id);
            mru.prepend(id);
        }
        for (auto &group : hidden)
            group.removeIf([&](uint id) { return !valid.contains(id); });
        hidden.removeIf([](const auto &pair) { return pair.value().isEmpty(); });
        if (panelName == "menu" && Actions::holdsMenu(active, state))
            return;
        if (panelName == "menu" && (next["id"] != active["id"] || next["pid"] != active["pid"] ||
                                    next["app"] != active["app"]))
            dismiss();
        if (next != active && (!panel || state["inhibited"].toBool(true))) {
            active = next;
            rebuild();
        }
    }
    Q_SCRIPTABLE void Toggle(QString which) {
        if (calledFromDBus()) {
            auto api = connection().interface();
            if (!api)
                return;
            auto pid = api->servicePid(message().service()).value();
            auto exe = QFileInfo(QString("/proc/%1/exe").arg(pid)).canonicalFilePath();
            if (exe.isEmpty() ||
                exe != QFileInfo(QCoreApplication::applicationDirPath() + "/dana-compatctl")
                           .canonicalFilePath())
                return;
        }
        if (live() && state["inhibited"].toBool(true))
            return;
        if (which == "menubar" || which == "commands") {
            auto tabs = menu->actions();
            if (!tabs.isEmpty()) {
                auto bar = menu;
                for (auto screen : extraBars.keys())
                    if (screen->name() == active["output"].toString())
                        bar = extraBars[screen]->findChild<QMenuBar *>();
                showMenu(bar, which == "commands" ? tabs.last() : tabs.first(), true);
            }
            return;
        }
        if (which == "hide" || which == "hideOthers" || which == "cycle") {
            const auto app = active["app"].toString();
            if (app.isEmpty())
                return;
            QList<uint> group;
            for (auto node : state["windows"].toArray()) {
                auto v = node.toObject();
                const auto key = v["app"].toString();
                if (v["minimized"].toBool() || v["parent"].toInt())
                    continue;
                uint id = v["id"].toInt();
                if (which == "cycle") {
                    if (key == app)
                        group.append(id);
                    continue;
                }
                if ((which == "hide" && app == key) || (which == "hideOthers" && app != key)) {
                    if (!hidden[key].contains(id))
                        hidden[key].append(id);
                    request("minimize", id);
                }
            }
            if (group.size() > 1)
                request("focus", group.at((group.indexOf(active["id"].toInt()) + 1) % group.size()));
            return;
        }
        bool old = which == panelName;
        dismiss();
        if (old ||
            !QStringList{"search", "overview", "groups", "control", "notifications", "banner"}.contains(
                which))
            return;
        panel = new Panel;
        panelName = which;
        panel->setObjectName(which);
        panel->dismiss = [this] { dismiss(); };
        panel->alpha = 219;
        auto box = new QVBoxLayout(panel);
        box->setContentsMargins(18, 16, 18, 18);
        box->setSpacing(11);
        bool center = which == "search" || which == "overview" || which == "groups";
        panel->setFixedSize(center ? qMin(690, desktop.width() - 24) : 384,
                            which == "banner"          ? 142
                            : which == "notifications" ? qMin(850, desktop.height() - 56)
                            : which == "control"       ? 383
                                                       : 408);
        if (which == "search")
            makeSearch(box);
        else if (which == "control")
            controls(box);
        else if (which == "groups")
            groups(box);
        else if (which == "overview")
            spaces(box);
        else
            notifications(box, which == "banner");
        if (live())
            panel->setScreen(QGuiApplication::screenAt(QCursor::pos()));
        pin(panel,
            center ? Layer::Anchors(Layer::AnchorTop)
                   : Layer::Anchors(Layer::AnchorRight | Layer::AnchorTop),
            Layer::LayerOverlay, -1, {0, center ? desktop.height() / 5 : 42, center ? 0 : 16, 0},
            which != "banner");
        panel->show();
        if (which == "search")
            panel->findChild<QLineEdit *>()->setFocus();
    }
};
} // namespace
int main(int argc, char **argv) {
    if (qEnvironmentVariable("QT_QPA_PLATFORM").startsWith("wayland") ||
        qEnvironmentVariableIsSet("WAYLAND_DISPLAY"))
        LayerShellQt::Shell::useLayerShell();
    QApplication app(argc, argv);
    app.setQuitOnLastWindowClosed(false);
    app.setDesktopFileName("org.danaos.Shell");
    app.setApplicationName("DanaShell");
    installThemeWatch();
    auto args = app.arguments();
    bool shot = args.value(1) == "--snapshot";
    if (args.value(1) == "--icons") {
        auto dir = args.value(2);
        if (!QDir().mkpath(dir))
            return 1;
        const int pixels = args.value(3) == "512" ? 512 : 128;
        for (auto key : names + QStringList{"Camera"})
            if (!glyph(key, pixels).pixmap(pixels).save(dir + "/" + appId(key) + ".png"))
                return 1;
        return 0;
    }
    if (!shot && !live()) {
        qCritical("DanaShell requires Qt Wayland");
        return 1;
    }
    auto bus = QDBusConnection::sessionBus();
    if (!shot && !bus.registerService("org.danaos.Shell"))
        return 1;
    if (!shot)
        exportLauncherIcons();
    Shell shell(shot ? QSize(1920, 1080) : app.primaryScreen()->size());
    qunsetenv("QT_WAYLAND_SHELL_INTEGRATION");
    if (shot) {
        shell.snapshot(args.value(2), args.value(3, "desktop"));
        return 0;
    }
    return app.exec();
}
#include "main.moc"
