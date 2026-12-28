#include "maintenance.hpp"
#include "power.hpp"
#include "settingsrows.hpp"
#include "region.hpp"
#include "../../languages.hpp"
#include "audio.hpp"
#include "appearance.hpp"
#include "labels.hpp"
#include "native.hpp"
#include "controls.hpp"
#include "wireless.hpp"

namespace DK {
namespace {
// Live screen geometry is read-only here. Editing coordinates still goes
// through the timed Wayland trial and its rollback helper.
class DisplayArrangement final : public QWidget {
    QComboBox *outputs;
    QVector<QPair<QRectF, QString>> targets;

  public:
    explicit DisplayArrangement(QComboBox *list) : outputs(list) {
        setObjectName("displayArrangement");
        setAccessibleName(tr2("Connected displays", "الشاشات المتصلة"));
        setFixedHeight(114);
        connect(outputs, &QComboBox::currentTextChanged, this, [this] { update(); });
        connect(qApp, &QGuiApplication::screenAdded, this, [this](QScreen *screen) {
            observe(screen);
            update();
        });
        connect(qApp, &QGuiApplication::screenRemoved, this, [this] { update(); });
        for (auto screen : qApp->screens())
            observe(screen);
    }
    void observe(QScreen *screen) {
        connect(screen, &QScreen::geometryChanged, this, [this] { update(); });
    }
    void mousePressEvent(QMouseEvent *e) override {
        if (e->button() != Qt::LeftButton)
            return;
        for (const auto &[bounds, name] : targets) {
            int index = outputs->findText(name);
            if (index >= 0 && bounds.contains(e->position())) {
                outputs->setCurrentIndex(index);
                return;
            }
        }
    }
    void paintEvent(QPaintEvent *) override {
        targets.clear();
        auto screens = qApp->screens();
        QRect desktop;
        for (auto screen : screens)
            desktop = desktop.united(screen->geometry());
        if (desktop.isEmpty())
            return;
        auto factor = qMin(double(width() - 18) / desktop.width(), 104. / desktop.height());
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        for (int i = 0; i < screens.size(); i++) {
            auto screen = screens[i];
            const QRect g = screen->geometry();
            QRectF tile((width() - factor * desktop.width()) / 2. + (g.x() - desktop.x()) * factor,
                        (height() - factor * desktop.height()) / 2. + (g.y() - desktop.y()) * factor,
                        g.width() * factor, g.height() * factor);
            tile = tile.adjusted(3, 3, -3, -3);
            if (tile.isEmpty())
                continue;
            targets.append({tile, screen->name()});
            bool selected = outputs->currentText() == screen->name() || screens.size() == 1;
            QPainterPath edge;
            edge.addRoundedRect(tile, 8, 8);
            p.save();
            p.setClipPath(edge);
            landscape(p, tile.toRect(), dark());
            p.fillRect(tile, QColor(18, 26, 48, selected ? 60 : 130));
            p.restore();
            p.setPen(
                QPen(selected ? palette().highlight().color() : QColor("#848da0"), selected ? 3 : 1));
            p.drawPath(edge);
            p.setPen(Qt::white);
            auto text = screen->name();
            if (text.isEmpty())
                text = tr2("Display", "شاشة") + " " + QString::number(i + 1);
            if (fontMetrics().horizontalAdvance(text) + 8 > tile.width())
                text = QString::number(i + 1);
            p.drawText(tile, Qt::AlignCenter, text);
        }
    }
};
class Preference : public QCheckBox {
  public:
    explicit Preference(const QString &title) : QCheckBox(title) {
        setMinimumHeight(40);
        setCursor(Qt::PointingHandCursor);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    }
    bool hitButton(const QPoint &pos) const override { return rect().contains(pos); }
    QSize sizeHint() const override { return {180, qMax(40, fontMetrics().height() + 18)}; }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        auto bounds = rect().adjusted(12, 1, -12, -1);
        const bool reverse = layoutDirection() == Qt::RightToLeft;
        QRectF pill(reverse ? bounds.left() : bounds.right() - 34, height() / 2. - 10, 34, 20);
        auto area = bounds.adjusted(reverse ? 46 : 0, 0, reverse ? 0 : -46, 0);
        p.setPen(palette().windowText().color());
        p.drawText(area,
                   Qt::AlignAbsolute | Qt::AlignVCenter | (reverse ? Qt::AlignRight : Qt::AlignLeft),
                   fontMetrics().elidedText(text(), Qt::ElideRight, area.width()));
        p.setPen(hasFocus() ? QPen(palette().highlight().color(), 1.) : Qt::NoPen);
        p.setBrush(isChecked() ? palette().highlight() : QBrush(QColor(135, 139, 148, 130)));
        p.drawRoundedRect(pill, 10, 10);
        p.setPen(Qt::NoPen);
        p.setBrush(Qt::white);
        p.drawEllipse(pill.topLeft() + QPointF((isChecked() != reverse) ? 24 : 10, 10), 8., 8.);
    }
};

class SettingsWindow : public Frame {
  public:
    SettingsWindow() : Frame(tr2("System Settings", "إعدادات النظام"), 924, 662) {
        setMinimumSize(685, 450);
        setObjectName("systemSettings");
        setStyleSheet(
            "QScrollBar:vertical{width:7px;background:transparent;margin:0;}QScrollBar::handle:"
            "vertical{background:rgba(135,142,158,92);border-radius:3px;min-height:40px;}QScrollBar::"
            "add-line:vertical,QScrollBar::sub-line:vertical{height:0;background:transparent;}"
            "QScrollBar::add-page:vertical,QScrollBar::sub-page:vertical{background:transparent;} "
            "QPushButton:disabled{color:rgba(137,145,160,165);}QComboBox{padding:6px 12px;border:1px "
            "solid rgba(129,140,160,70);border-radius:9px;background:rgba(123,133,148,18);} "
            "QComboBox::drop-down{border:none;width:24px;}");
    }
    ~SettingsWindow() override {
        // Stop outstanding device queries before their target controls disappear.
        for (auto p : findChildren<QProcess *>()) {
            if (p->state() == QProcess::NotRunning)
                continue;
            p->disconnect();
            p->kill();
            p->waitForFinished(500);
        }
    }
    void paintEvent(QPaintEvent *event) override {
        Frame::paintEvent(event);
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        QRectF panel(rtl() ? width() - 244 : 6, 6, 238, height() - 12);
        p.setPen(QPen(QColor(135, 155, 178, 32)));
        QLinearGradient tint(panel.topLeft(), panel.bottomRight());
        const bool d = dark();
        tint.setColorAt(0, d ? QColor("#2e3441") : QColor("#e9eef6"));
        tint.setColorAt(1, d ? QColor("#262935") : QColor("#e4e8f0"));
        p.setBrush(tint);
        p.drawRoundedRect(panel, 18, 18);
        auto accent = accentColor();
        accent.setAlpha(5 + tintLevel() / 8);
        p.setBrush(accent);
        p.setPen(Qt::NoPen);
        p.drawRoundedRect(panel, 16, 16);
    }
};

QIcon badge(QString symbol, QString color) {
    QPixmap pm(60, 60);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    QLinearGradient g(0, 0, 0, 60);
    g.setColorAt(0, QColor(color).lighter(118));
    g.setColorAt(1, QColor(color).darker(108));
    p.setPen(Qt::NoPen);
    p.setBrush(g);
    p.drawRoundedRect(1, 1, 58, 58, 14, 14);
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(Qt::white, 4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    if (symbol == "wifi") {
        for (int r : {27, 18, 9})
            p.drawArc(QRect(30 - r, 44 - r, r * 2, r * 2), 42 * 16, 96 * 16);
        p.setBrush(Qt::white);
        p.drawEllipse(QPoint(30, 44), 2, 2);
    } else if (symbol == "bt") {
        p.drawPolyline(QPolygon({{17, 17}, {42, 41}, {29, 51}, {29, 9}, {42, 19}, {17, 43}}));
    } else if (symbol == "screen") {
        p.drawRoundedRect(10, 13, 40, 28, 3, 3);
        p.drawLine(30, 41, 30, 47);
        p.drawLine(22, 47, 38, 47);
    } else if (symbol == "power") {
        p.drawRoundedRect(10, 20, 37, 21, 4, 4);
        p.fillRect(15, 25, 20, 11, Qt::white);
        p.drawLine(51, 27, 51, 34);
    } else if (symbol == "person") {
        p.setBrush(Qt::white);
        p.drawEllipse(QPoint(30, 20), 8, 8);
        p.drawChord(13, 34, 34, 23, 0, 180 * 16);
    } else if (symbol == "lock") {
        p.drawRoundedRect(16, 26, 28, 22, 4, 4);
        p.drawArc(QRect(21, 12, 18, 28), 0, 180 * 16);
        p.drawLine(30, 35, 30, 40);
    } else if (symbol == "globe") {
        p.drawEllipse(QPoint(30, 30), 20, 20);
        p.drawEllipse(QPoint(30, 30), 9, 20);
        p.drawLine(10, 30, 50, 30);
    } else if (symbol == "gear") {
        p.drawEllipse(QPoint(30, 30), 15, 15);
        p.drawEllipse(QPoint(30, 30), 6, 6);
        p.translate(30, 30);
        for (int i = 0; i < 10; i++) {
            p.drawLine(0, -16, 0, -20);
            p.rotate(36);
        }
    } else if (symbol == "sound") {
        p.setBrush(Qt::white);
        p.drawPolygon(QPolygon({{10, 25}, {18, 25}, {29, 16}, {29, 44}, {18, 35}, {10, 35}}));
        p.setBrush(Qt::NoBrush);
        p.drawArc(9, 10, 40, 40, -40 * 16, 80 * 16);
        p.drawArc(18, 19, 22, 22, -40 * 16, 80 * 16);
    } else if (symbol == "keyboard") {
        p.drawRoundedRect(8, 16, 44, 28, 4, 4);
        for (int y : {23, 30})
            for (int x = 15; x < 50; x += 7)
                p.drawPoint(x, y);
        p.drawLine(21, 37, 39, 37);
    } else if (symbol == "search") {
        p.drawEllipse(QPoint(26, 26), 14, 14);
        p.drawLine(36, 36, 48, 48);
    } else if (symbol == "apps") {
        p.setBrush(Qt::white);
        p.setPen(Qt::NoPen);
        for (int x : {11, 32})
            for (int y : {11, 32})
                p.drawRoundedRect(x, y, 17, 17, 5, 5);
    } else if (symbol == "bell") {
        QPainterPath bell;
        bell.moveTo(12, 41);
        bell.cubicTo(23, 36, 10, 11, 30, 11);
        bell.cubicTo(50, 11, 37, 36, 48, 41);
        bell.closeSubpath();
        p.fillPath(bell, Qt::white);
        p.drawArc(24, 39, 12, 10, 205 * 16, 130 * 16);
    } else if (symbol == "access") {
        p.setBrush(Qt::white);
        p.drawEllipse(26, 8, 8, 8);
        p.drawLine(13, 22, 47, 22);
        p.drawLine(30, 22, 30, 32);
        p.drawLine(30, 32, 20, 48);
        p.drawLine(30, 32, 40, 48);
    } else if (symbol == "wallet") {
        p.drawRoundedRect(10, 15, 40, 30, 6, 6);
        p.drawLine(11, 24, 49, 24);
        p.drawLine(17, 35, 25, 35);
    } else if (symbol == "dock" || symbol == "bar" || symbol == "pad") {
        p.drawRoundedRect(10, 14, 40, 32, 5, 5);
        if (symbol == "bar")
            p.drawLine(10, 24, 50, 24);
        if (symbol == "dock")
            for (int x : {19, 26, 33, 40})
                p.drawPoint(x, 38);
        if (symbol == "pad")
            p.drawLine(25, 40, 35, 40);
    } else if (symbol == "scene") {
        p.drawEllipse(QPoint(21, 19), 5, 5);
        p.drawPolyline(QPolygon{{10, 42}, {23, 29}, {29, 35}, {39, 22}, {51, 40}});
    } else if (symbol == "appearance") {
        p.drawEllipse(QPoint(30, 30), 19, 19);
        p.setBrush(Qt::white);
        p.drawChord(11, 11, 38, 38, 90 * 16, 180 * 16);
    } else if (symbol == "mouse") {
        p.drawRoundedRect(17, 8, 26, 44, 13, 13);
        p.drawLine(30, 16, 30, 24);
    } else if (symbol == "clock") {
        p.drawEllipse(QPoint(30, 30), 21, 21);
        p.drawLine(30, 15, 30, 30);
        p.drawLine(30, 30, 40, 35);
    } else {
        QFont font("DejaVu Sans");
        font.setPixelSize(39);
        p.setFont(font);
        p.drawText(pm.rect(), Qt::AlignCenter, symbol);
    }
    return QIcon(pm);
}
struct Pane {
    QString id, title, symbol, color, keywords;
    bool child = false;
};

class Navigator : public QObject {
    SettingsWindow *window;
    QToolButton *back, *next;
    QVector<QString> history;
    int index = -1;
    QListWidgetItem *lookup(const QString &id) const {
        for (int n = 0; n < side->count(); ++n)
            if (side->item(n)->data(Qt::UserRole) == id)
                return side->item(n);
        return nullptr;
    }
    void selectRoute(QListWidgetItem *item) {
        if (!item)
            return;
        if (item->isHidden()) {
            const auto id = item->data(Qt::UserRole).toString();
            item = lookup(id == "appnames"    ? "applications"
                          : id == "sync"      ? "services"
                          : id == "shortcuts" ? "keyboard"
                                              : "general");
        }
        QSignalBlocker freeze(side);
        side->setCurrentItem(item);
        if (item && !item->isHidden())
            side->scrollToItem(item, QAbstractItemView::EnsureVisible);
    }
    void visit(QString id, bool record = true) {
        auto item = lookup(id);
        if (!item)
            return;
        if (record && history.value(index) != id) {
            history.resize(index + 1);
            history << id;
            index++;
        }
        back->setEnabled(index > 0);
        next->setEnabled(index + 1 < history.size());
        selectRoute(item);
        window->heading->setText(item->text());
        stack->setCurrentIndex(side->row(item));
        if (auto area = qobject_cast<QScrollArea *>(stack->currentWidget()))
            area->verticalScrollBar()->setValue(0);
    }

  public:
    QMap<QString, QVBoxLayout *> pages;
    QListWidget *side = new QListWidget;
    QStackedWidget *stack = new QStackedWidget;
    QLineEdit *search = new QLineEdit;
    explicit Navigator(SettingsWindow *w) : QObject(w), window(w) {
        auto row = new QHBoxLayout;
        w->body->addLayout(row);
        row->setContentsMargins(14, 0, 11, 12);
        row->setSpacing(18);
        auto rail = new QWidget;
        rail->setFixedWidth(222);
        auto items = new QVBoxLayout(rail);
        items->setContentsMargins(0, 0, 0, 0);
        items->setSpacing(8);
        search->setObjectName("settingsSearch");
        search->setClearButtonEnabled(true);
        search->setPlaceholderText(tr2("Search", "بحث"));
        search->setAccessibleName(tr2("Search settings", "البحث في الإعدادات"));
        search->setStyleSheet(
            "QLineEdit{background:rgba(125,132,148,27);border-radius:10px;padding:6px 10px;}");
        items->addWidget(search);
        auto profile = new QPushButton;
        profile->setObjectName("route.accounts");
        profile->setIcon(badge("person", "#8e9cba"));
        profile->setIconSize({38, 38});
        profile->setText("  " + qEnvironmentVariable("USER", tr2("My account", "حسابي")) + "\n  " +
                         tr2("Local account", "حساب محلي"));
        profile->setStyleSheet("QPushButton{padding:6px "
                               "8px;text-align:left;background:transparent;border-radius:11px;}"
                               "QPushButton:hover{background:rgba(128,139,158,30);}");
        profile->setCursor(Qt::PointingHandCursor);
        items->addWidget(profile);
        connect(profile, &QPushButton::clicked, this, [this] { open("accounts"); });
        items->addWidget(side, 1);
        side->setObjectName("settingsSidebar");
        side->setIconSize({19 + sidebarSize() * 3, 19 + sidebarSize() * 3});
        side->setFrameShape(QFrame::NoFrame);
        side->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        side->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
        side->setTextElideMode(Qt::ElideRight);
        side->setStyleSheet(
            QString("QListWidget{background:transparent;outline:none;border:0;font-size:%1px;}"
                    "QListWidget::item{height:%2px;padding:0 7px;border-radius:10px;}"
                    "QListWidget::item:hover{background:rgba(125,139,160,30);}"
                    "QListWidget::item:selected{background:palette(highlight);color:white;}"
                    "QScrollBar:vertical{width:5px;}")
                .arg(qApp->font().pixelSize() + sidebarSize() - 1)
                .arg(29 + sidebarSize() * 4));
        connect(side, &QListWidget::itemClicked, this, [this](QListWidgetItem *item) {
            auto id = item->data(Qt::UserRole).toString();
            if (stack->currentWidget() && stack->currentWidget()->objectName() != id)
                visit(id);
        });
        row->addWidget(rail);
        stack->setObjectName("settingsPages");
        row->addWidget(stack, 1);
        auto empty = label(tr2("No matching settings", "لا توجد إعدادات مطابقة"));
        empty->setAlignment(Qt::AlignCenter);
        empty->hide();
        row->addWidget(empty, 1);
        back = button(rtl() ? "›" : "‹", tr2("Back", "رجوع"));
        next = button(rtl() ? "‹" : "›", tr2("Forward", "تقدم"));
        back->setObjectName("settingsBack");
        next->setObjectName("settingsNext");
        for (auto b : {back, next}) {
            b->setFixedSize(34, 32);
            b->setStyleSheet("QToolButton{font-size:24px;font-weight:500;padding:0;background:rgba(135,"
                             "143,157,22);border-radius:15px;}QToolButton:hover{background:rgba(135,"
                             "143,157,55);}QToolButton:disabled{color:rgba(135,143,157,108);}");
        }
        auto at = w->bar->indexOf(w->heading);
        w->bar->insertSpacing(at++, 178);
        w->bar->insertWidget(at++, back);
        w->bar->insertSpacing(at++, 4);
        w->bar->insertWidget(at++, next);
        w->bar->insertSpacing(at, 12);
        w->heading->setStyleSheet("font-size:17px;font-weight:650;");
        connect(back, &QToolButton::clicked, this, [this] {
            if (index > 0) {
                search->clear();
                visit(history[--index], false);
            }
        });
        connect(next, &QToolButton::clicked, this, [this] {
            if (index + 1 < history.size()) {
                search->clear();
                visit(history[++index], false);
            }
        });
        w->command("go.back", "Go", back->toolTip(), "Meta+[", [this] { back->click(); });
        w->command("go.forward", "Go", next->toolTip(), "Meta+]", [this] { next->click(); });
        w->command("edit.find", "Edit", search->accessibleName(), "Meta+F", [this] {
             search->setFocus();
             search->selectAll();
         })->setShortcuts({QKeySequence("Meta+F"), QKeySequence("Ctrl+F")});
        connect(side, &QListWidget::currentRowChanged, this, [this](int n) {
            if (n >= 0)
                visit(side->item(n)->data(Qt::UserRole).toString());
        });
        connect(search, &QLineEdit::textChanged, this, [this, empty](QString q) {
            q = q.trimmed();
            QSignalBlocker freeze(side);
            int first = -1;
            for (int i = 0; i < side->count(); i++) {
                auto it = side->item(i);
                QString terms = it->text() + " " + it->data(Qt::UserRole + 1).toString() + " " +
                                it->data(Qt::UserRole).toString();
                for (auto b : stack->widget(i)->findChildren<QAbstractButton *>())
                    if (!b->objectName().startsWith("route."))
                        terms += " " + b->text();
                it->setHidden(q.isEmpty() ? it->data(Qt::UserRole + 2).toBool()
                                          : !terms.contains(q, Qt::CaseInsensitive));
                if (!it->isHidden() &&
                    (first < 0 ||
                     it->data(Qt::UserRole).toString().compare(q, Qt::CaseInsensitive) == 0 ||
                     it->text().compare(q, Qt::CaseInsensitive) == 0))
                    first = i;
            }
            stack->setVisible(first >= 0);
            empty->setVisible(first < 0);
            if (q.isEmpty() && stack->currentWidget())
                selectRoute(lookup(stack->currentWidget()->objectName()));
            if (!q.isEmpty() && first >= 0)
                visit(side->item(first)->data(Qt::UserRole).toString());
        });
    }
    void add(const Pane &p) {
        auto icon =
            p.id == "general" || p.id == "updates" ? glyph("Settings") : badge(p.symbol, p.color);
        auto item = new QListWidgetItem(icon, p.title, side);
        item->setToolTip(p.title);
        item->setData(Qt::UserRole, p.id);
        item->setData(Qt::UserRole + 1, p.keywords);
        item->setData(Qt::UserRole + 2, p.child);
        item->setHidden(p.child);
        auto scroller = new QScrollArea;
        scroller->setFrameShape(QFrame::NoFrame);
        scroller->setWidgetResizable(true);
        scroller->setStyleSheet("QScrollArea{background:transparent;border:0;}QScrollArea>QWidget>"
                                "QWidget{background:transparent;}");
        scroller->setObjectName(p.id);
        auto body = new QWidget;
        auto layout = new QVBoxLayout(body);
        layout->setAlignment(Qt::AlignTop);
        layout->setSpacing(10);
        layout->setContentsMargins(9, 3, 14, 18);
        scroller->setWidget(body);
        stack->addWidget(scroller);
        pages.insert(p.id, layout);
    }
    void open(QString id) {
        search->clear();
        visit(pages.contains(id) ? id : "general");
    }
    void link(QBoxLayout *box, QString id) {
        auto item = lookup(id);
        if (!item)
            return;
        auto b = new QPushButton;
        b->setObjectName("route." + id);
        b->setAccessibleName(item->text());
        b->setStyleSheet("QPushButton{background:transparent;padding:0;text-align:left;border-radius:"
                         "8px;}QPushButton:hover{background:rgba(123,143,169,31);}QPushButton:pressed{"
                         "background:rgba(123,143,169,52);}");
        b->setCursor(Qt::PointingHandCursor);
        auto row = new QHBoxLayout(b);
        row->setContentsMargins(12, 6, 14, 6);
        auto icon = new QLabel;
        icon->setPixmap(item->icon().pixmap(QSize(23, 23)));
        row->addWidget(icon);
        row->addSpacing(4);
        row->addWidget(label(item->text()), 1);
        QString detail;
        if (id == "system")
            detail = tr2("DanaOS", "دانة");
        if (id == "language")
            detail = territoryLabel(RegionFormats().locale);
        if (id == "datetime")
            detail = QString::fromUtf8(QTimeZone::systemTimeZoneId()).replace('_', ' ');
        if (id == "storage") {
            auto root = QStorageInfo::root();
            if (root.isValid() && root.isReady() && root.bytesTotal() > 0)
                detail = QLocale().formattedDataSize(root.bytesAvailable(), 1) + tr2(" free", " متاحة");
        }
        if (!detail.isEmpty()) {
            auto value = label(detail);
            if (id == "language")
                value->setObjectName("regionSummary");
            value->setStyleSheet("color:palette(placeholder-text);font-size:13px;");
            row->addWidget(value);
        }
        auto arrow = label(rtl() ? "‹" : "›");
        arrow->setStyleSheet("color:#939dab;font-size:20px");
        row->addWidget(arrow);
        for (auto l : b->findChildren<QLabel *>())
            l->setAttribute(Qt::WA_TransparentForMouseEvents);
        b->setMinimumHeight(qMax(40, b->fontMetrics().height() + 16));
        connect(b, &QPushButton::clicked, this, [this, id] { open(id); });
        box->addWidget(b);
    }
};
void presentation(QBoxLayout *box, QIcon icon, QString title, QString sub) {
    auto row = new QHBoxLayout;
    row->setContentsMargins(7, 5, 7, 7);
    row->setSpacing(15);
    auto art = new QLabel;
    art->setPixmap(icon.pixmap(56, 56));
    row->addWidget(art);
    auto lines = new QVBoxLayout;
    lines->setSpacing(3);
    auto header = label(title);
    header->setStyleSheet("font-weight:650;font-size:18px;");
    lines->addWidget(header);
    auto hint = label(sub);
    hint->setStyleSheet("color:palette(placeholder-text);");
    lines->addWidget(hint);
    row->addLayout(lines, 1);
    box->addLayout(row);
}
} // namespace
void onlineServices(Frame *, QVBoxLayout *, QVBoxLayout *, QVBoxLayout *, QCheckBox *);
Frame *settings(QString page) {
    if (page == "install")
        return installWindow();
    auto w = new SettingsWindow;
    auto nav = new Navigator(w);
    const Pane panes[] = {
        {"services", tr2("Internet Accounts", "حسابات الإنترنت"), "☁", "#118bf4",
         "icloud wallet apple pay google drive cloud خدمات دفع محفظة"},
        {"sync", tr2("Cloud Sync", "المزامنة السحابية"), "☁", "#087ff2",
         "icloud drive sync automatic سحابة مزامنة تلقائية", true},
        {"wallet", tr2("Wallet & Payments", "المحفظة والدفع"), "wallet", "#47566a",
         "apple pay google pay wallet بطاقات محفظة الدفع"},
        {"wifi", rtl() ? QStringLiteral("واي فاي") : QStringLiteral("Wi-Fi"), "wifi", "#1789ff",
         "Wi-Fi لاسلكي"},
        {"bluetooth", rtl() ? QStringLiteral("بلوتوث") : QStringLiteral("Bluetooth"), "bt", "#167df0",
         "Bluetooth pairing اقتران"},
        {"network", tr2("Network", "الشبكة"), "globe", "#2697ff", "ethernet vpn اتصالات"},
        {"power", tr2("Battery & Power", "البطارية والطاقة"), "power", "#22af59", "energy"},
        {"general", tr2("General", "عام"), "gear", "#87909e", ""},
        {"access", tr2("Accessibility", "تسهيلات الاستخدام"), "access", "#2488e3",
         "contrast text size حركة تباين خط"},
        {"appearance", tr2("Appearance", "المظهر"), "appearance", "#555e72",
         "color theme dark سمة مظهر الأيقونات لون التمييز glass icons accent tint"},
        {"menubar", tr2("Menu Bar", "شريط القائمة"), "bar", "#858f9d", "clock ساعة"},
        {"dock", tr2("Desktop & Dock", "سطح المكتب والدوك"), "dock", "#358cc3",
         "icons magnify شريط التطبيقات"},
        {"displays", tr2("Displays", "الشاشات"), "screen", "#298df7",
         "scale resolution position تحجيم دقة موضع"},
        {"wallpaper", tr2("Wallpaper", "خلفية الشاشة"), "scene", "#16aca8", "desktop"},
        {"notifications", tr2("Notifications", "الإشعارات"), "bell", "#f0444e", "alerts"},
        {"sound", tr2("Sound", "الصوت"), "sound", "#ed4352", "speaker microphone volume ميكروفون"},
        {"focus", tr2("Focus", "التركيز"), "☾", "#774eef", "quiet"},
        {"lock", tr2("Lock Screen", "شاشة القفل"), "lock", "#828c9e", "password"},
        {"privacy", tr2("Privacy & Security", "الخصوصية والأمن"), "lock", "#2089e8",
         "permissions أذونات"},
        {"accounts", tr2("Users & Groups", "المستخدمون والمجموعات"), "person", "#747e90",
         "password حساب كلمة المرور"},
        {"keyboard", tr2("Keyboard", "لوحة المفاتيح"), "keyboard", "#848f9b",
         "shortcuts تخطيط اختصارات"},
        {"mouse", tr2("Mouse", "الماوس"), "mouse", "#8c96a8", "pointer مؤشر"},
        {"trackpad", tr2("Trackpad", "لوحة التعقب"), "pad", "#8e99a6", "touchpad لمس"},
        {"search", tr2("Search", "البحث"), "search", "#476de6", "spotlight index results نتائج البحث"},
        {"applications", tr2("Applications", "التطبيقات"), "apps", "#2085f6",
         "apps delver notes preview capture software disks تفضيلات التطبيقات"},
        {"appnames", tr2("Arabic App Names", "أسماء التطبيقات العربية"), "apps", "#335ccd",
         "translate aliases تعريب ترجمة تسميات برامج خارجية", true},
        {"shortcuts", tr2("Keyboard Shortcuts", "اختصارات لوحة المفاتيح"), "keyboard", "#56667b",
         "keyboard shortcuts مفاتيح الأوامر", true},
        {"system", tr2("About", "حول"), "ⓘ", "#8e98aa", "system version kernel النظام", true},
        {"updates", tr2("Software Update", "تحديث البرامج"), "gear", "#878f9d", "packages حزم استرداد استعادة تلقائي recovery rollback automatic", true},
        {"storage", tr2("Storage", "التخزين"), "▤", "#8d98a7", "disk space أقراص", true},
        {"login", tr2("Login Items", "عناصر الدخول"), "person", "#8c96a8",
         "startup autostart بدء التشغيل", true},
        {"language", tr2("Language & Region", "اللغة والمنطقة"), "globe", "#368af2",
         "translate offline live text OCR ترجمة النص الحي تعديل التاريخ arabic english languages region calendar hijri gregorian temperature units date numbers "
         "currency week العربية الإنجليزية التقويم الهجري الميلادي المنطقة التنسيقات القياس الحرارة "
         "الأسبوع الأرقام العملات",
         true},
        {"datetime", tr2("Date & Time", "التاريخ والوقت"), "clock", "#eb5e4a", "timezone clock ساعة",
         true},
        {"devices", tr2("System Report", "تقرير النظام"), "screen", "#408ade", "devices drivers firmware تعريفات أجهزة بطاقات", true},
        {"welcome", tr2("Setup Assistant", "مساعد الإعداد"), "gear", "#9097a6", "welcome مرحبا", true},
        {"backup", tr2("Backups", "النسخ الاحتياطي"), "clock", "#1ab882", "archive restore استعادة",
         true}};
    // Keep search results and navigation in the same order as the main sidebar.
    const QStringList order{"wifi",      "bluetooth",  "network",       "power",       "general",
                            "access",    "appearance", "menubar",       "dock",        "displays",
                            "wallpaper", "search",     "notifications", "sound",       "focus",
                            "lock",      "privacy",    "accounts",      "services",    "wallet",
                            "keyboard",  "mouse",      "trackpad",      "applications"};
    for (const auto &id : order)
        for (const auto &pane : panes)
            if (pane.id == id)
                nav->add(pane);
    for (const auto &pane : panes)
        if (!order.contains(pane.id))
            nav->add(pane);
    auto &section = nav->pages;
    // Start on a static page so a direct Wi-Fi deep link still triggers discovery.
    nav->stack->setCurrentIndex(order.indexOf("general"));

    auto introPage = [&](QString id, QString title, QString text) {
        for (const auto &p : panes)
            if (id == p.id) {
                presentation(section[id], badge(p.symbol, p.color), title, text);
                break;
            }
    };
    introPage("keyboard", tr2("Input sources", "مصادر الإدخال"),
              tr2("Use Control + Space to cycle through your keyboard layouts.",
                  "استخدم Control + Space للتبديل بين تخطيطات لوحة المفاتيح."));
    introPage("wifi", tr2("Wireless networks", "الشبكات اللاسلكية"),
              tr2("Choose a nearby network to connect.", "اختر شبكة قريبة للاتصال بها."));
    introPage("network", tr2("Connections", "الاتصالات"),
              tr2("Choose a saved connection to view its addresses and DNS settings.",
                  "اختر اتصالًا محفوظًا لمراجعة عناوين الشبكة وإعدادات DNS."));
    introPage("bluetooth", tr2("Nearby accessories", "الملحقات القريبة"),
              tr2("Connect a paired device or start pairing a new accessory.",
                  "اتصل بجهاز مقترن أو ابدأ إقران ملحق جديد."));
    introPage("privacy", tr2("App permissions", "أذونات التطبيقات"),
              tr2("Review Flatpak permissions granted through portals and any sandbox overrides for "
                  "your account.",
                  "راجع أذونات تطبيقات Flatpak الممنوحة عبر البوابات واستثناءات العزل لحسابك."));
    introPage("menubar", tr2("Menu bar items", "عناصر شريط القائمة"),
              tr2("Choose which shortcuts appear next to the clock.",
                  "اختر الاختصارات التي تظهر بجوار الساعة."));
    introPage("notifications", tr2("Banners", "اللافتات"),
              tr2("New notifications stay in Notification Center even when banners are hidden.",
                  "تبقى الإشعارات في مركز الإشعارات عند إخفاء اللافتات."));
    introPage("focus", tr2("Do Not Disturb", "عدم الإزعاج"),
              tr2("Silence notification banners until you turn this off.",
                  "اكتم لافتات الإشعارات حتى تعطل هذا الخيار."));
    introPage("access", tr2("Display & motion", "الشاشة والحركة"),
              tr2("Adjust text, contrast and motion across DanaOS.",
                  "اضبط النص والتباين والحركة في واجهة دانة."));
    introPage("devices", tr2("Hardware & connections", "الأجهزة والاتصالات"),
              tr2("Select a category to view its current status.", "اختر فئة لعرض حالتها الحالية."));
    introPage("power", tr2("Energy use", "استهلاك الطاقة"),
              tr2("Monitor battery use and set a one-time wake timer.",
                  "تابع استهلاك البطارية واضبط مؤقّت الإيقاظ لمرة واحدة."));
    auto general = section["general"];
    auto hero = new QVBoxLayout;
    hero->setContentsMargins(6, 5, 6, 7);
    hero->setSpacing(5);
    auto icon = new QLabel;
    icon->setPixmap(glyph("Settings", 144).pixmap(72, 72));
    icon->setAlignment(Qt::AlignCenter);
    auto title = label(tr2("General", "عام"));
    title->setStyleSheet("font-size:21px;font-weight:650;");
    title->setAlignment(Qt::AlignCenter);
    auto hint =
        label(tr2("Manage system updates, storage, language and other options for this computer.",
                  "إدارة تحديثات النظام والتخزين واللغة وخيارات هذا الكمبيوتر."));
    hint->setAlignment(Qt::AlignCenter);
    hint->setStyleSheet("color:#818c9e;");
    hero->addWidget(icon);
    hero->addWidget(title);
    hero->addWidget(hint);
    general->addLayout(hero);
    auto links = [=](QBoxLayout *layout, QStringList ids) {
        auto box = group(layout);
        for (int i = 0; i < ids.size(); ++i) {
            if (i)
                divider(box);
            nav->link(box, ids[i]);
        }
    };
    links(section["services"], {"sync", "wallet"});
    onlineServices(w, section["services"], section["sync"], section["wallet"],
                   new Preference(tr2("Sync every 10 minutes", "المزامنة كل ١٠ دقائق")));
    links(general, {"system", "updates", "storage"});
    links(general, {"login", "language", "datetime", "backup"});
    auto printers = panel(general);
    auto printerStatus = label("");
    printers->addWidget(printerStatus);
    push(printers, tr2("Printers and print queues", "الطابعات وقوائم الطباعة"), [=] {
        if (!QProcess::startDetached("system-config-printer", QStringList{}))
            printerStatus->setText(tr2("Printer settings are unavailable.", "إعدادات الطابعات غير متوفرة."));
    })->setObjectName("managePrinters");
    push(printers, tr2("Check printer status", "فحص حالة الطابعات"), [=] {
        run(w,"lpstat",{"-p","-d"},printerStatus);
    });
    links(general, {"devices", "welcome"});
    auto stack = nav->stack;
    auto toggle = [](QBoxLayout *v, QString key, QString title, bool defaultValue = false) {
        auto t = new Preference(title);
        t->setObjectName(key);
        t->setChecked(prefs().value(key, defaultValue).toBool());
        QObject::connect(t, &QCheckBox::toggled, t, [key](bool val) {
            auto cfg = prefs();
            cfg.setValue(key, val);
            cfg.sync();
            notifySettings();
        });
        v->addWidget(t);
    };
    auto applications = section["applications"];
    applications->addWidget(
        label(tr2("These defaults apply to new windows.", "تنطبق هذه التفضيلات على النوافذ الجديدة.")));
    captionRow(applications, appTitle("org.danaos.Delver", "Delver"), "Delver");
    auto files = group(applications);
    toggle(files, "filesList", tr2("Open folders in list view", "فتح المجلدات في عرض القائمة"));
    divider(files);
    toggle(files, "filesHidden", tr2("Show hidden files", "إظهار الملفات المخفية"));
    captionRow(applications, tr2("Apps", "التطبيقات"), "Apps");
    toggle(group(applications), "appsList",
           tr2("Start with a list of applications", "البدء بقائمة التطبيقات"));
    captionRow(applications, tr2("Notes", "الملاحظات"), "Notes");
    auto notes = group(applications);
    toggle(notes, "notesWrap", tr2("Wrap lines to fit the window", "التفاف النص ضمن النافذة"), true);
    divider(notes);
    toggle(notes, "notesMono", tr2("Use a fixed-width font", "استخدام خط ثابت العرض"));
    divider(notes);
    toggle(notes, "notesCounts", tr2("Show character count", "إظهار عدد الأحرف"), true);
    captionRow(applications, tr2("Preview", "المعاينة"), "Preview");
    toggle(group(applications), "actualSize",
           tr2("Open images at actual size", "فتح الصور بالحجم الفعلي"));
    captionRow(applications, tr2("Screen Capture", "التقاط الشاشة"), "Capture");
    auto captureGroup = group(applications);
    toggle(captureGroup, "capturePointer",
           tr2("Include pointer in screenshots", "تضمين المؤشر في لقطات الشاشة"));
    divider(captureGroup);
    auto delay = new QSpinBox;
    delay->setObjectName("captureSeconds");
    delay->setRange(0, 60);
    delay->setSuffix(tr2(" sec", " ثانية"));
    delay->setValue(prefs().value("captureSeconds", 2).toInt());
    settingRow(captureGroup, tr2("Capture delay", "تأخير الالتقاط"), delay);
    QObject::connect(delay, &QSpinBox::valueChanged, w,
                     [](int v) { prefs().setValue("captureSeconds", v); });
    captionRow(applications, appTitle("org.danaos.Software", "Software"), "Software");
    toggle(group(applications), "showAppIds",
           tr2("Show application IDs in results", "إظهار معرّفات التطبيقات في النتائج"), true);
    captionRow(applications, tr2("Disk Utility", "أداة الأقراص"), "Disks");
    toggle(group(applications), "disksExpanded",
           tr2("Expand devices to show volumes", "توسيع الأجهزة لإظهار وحدات التخزين"), true);
    links(applications, {"appnames"});
    auto aliases = section["appnames"];
    presentation(
        aliases, glyph("Apps", 128), tr2("Arabic names", "أسماء التطبيقات العربية"),
        tr2("Choose an application and set its name in Arabic. Its launch command stays the same.",
            "اختر برنامجًا واكتب الاسم الذي سيظهر بالعربية. يظل أمر تشغيله كما هو."));
    auto aliasBox = panel(aliases);
    auto aliasList = new QComboBox;
    aliasList->setObjectName("aliasList");
    aliasList->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    aliasList->setMinimumContentsLength(16);
    aliasList->setMaximumWidth(320);
    settingRow(aliasBox, tr2("Application", "التطبيق"), aliasList);
    auto aliasId = label("");
    aliasId->setStyleSheet("color:palette(placeholder-text);");
    aliasId->setTextInteractionFlags(Qt::TextSelectableByMouse);
    aliasBox->addWidget(aliasId);
    auto aliasEdit = new QLineEdit;
    aliasEdit->setObjectName("aliasEdit");
    aliasEdit->setMaxLength(48);
    aliasEdit->setLayoutDirection(Qt::RightToLeft);
    aliasEdit->setAccessibleName(tr2("Arabic name", "الاسم العربي"));
    aliasBox->addWidget(aliasEdit);
    auto aliasActions = new QHBoxLayout;
    aliasBox->addLayout(aliasActions);
    auto aliasStatus = label("");
    aliasBox->addWidget(aliasStatus);
    auto saveAs = [=](QString title) {
        auto id = aliasList->currentData().toString();
        if (id.isEmpty())
            return;
        auto entries = prefs().value("arabicAppNames").toStringList();
        entries.removeIf([=](const QString &entry) { return entry.startsWith(id + "="); });
        if (!title.isEmpty())
            entries << id + "=" + title;
        prefs().setValue("arabicAppNames", entries);
        notifySettings();
        if (rtl())
            aliasList->setItemText(aliasList->currentIndex(),
                                   appTitle(id, aliasList->currentData(Qt::UserRole + 1).toString()));
        aliasEdit->setText(title);
        aliasStatus->setText(tr2("Reopen Apps or Search to see the change.",
                                 "افتح التطبيقات أو البحث من جديد لعرض التغيير."));
    };
    auto reset = push(aliasActions, tr2("Use default", "استعادة الاسم الأصلي"), [=] { saveAs({}); });
    reset->setObjectName("aliasReset");
    auto save = push(aliasActions, tr2("Save name", "حفظ الاسم"), [=] {
        auto text = aliasEdit->text().simplified();
        if (text.isEmpty() ||
            text.contains(QRegularExpression("[\\p{Cc}\\x{202a}-\\x{202e}\\x{2066}-\\x{2069}]"))) {
            aliasStatus->setText(tr2("Enter a valid name.", "اكتب اسمًا صالحًا."));
            return;
        }
        saveAs(text);
    });
    save->setObjectName("aliasSave");
    QObject::connect(aliasList, &QComboBox::currentIndexChanged, w, [=] {
        auto id = aliasList->currentData().toString();
        aliasId->setText(id);
        aliasEdit->clear();
        aliasEdit->setPlaceholderText(aliasList->currentText());
        for (const auto &entry : prefs().value("arabicAppNames").toStringList())
            if (entry.startsWith(id + "="))
                aliasEdit->setText(entry.mid(id.size() + 1));
        aliasStatus->clear();
    });
    QObject::connect(stack, &QStackedWidget::currentChanged, w, [=](int i) {
        if (i < 0 || stack->widget(i)->objectName() != "appnames" || aliasList->count())
            return;
        QSet<QString> seen;
        for (auto root : Place::standardLocations(Place::ApplicationsLocation)) {
            QDir dir(root);
            for (auto file : dir.entryList({"*.desktop"}, QDir::Files | QDir::Readable)) {
                if (seen.contains(file) || file.startsWith("org.danaos.") || file.contains("="))
                    continue;
                seen.insert(file);
                QSettings entry(dir.filePath(file), QSettings::IniFormat);
                entry.beginGroup("Desktop Entry");
                auto title = entry.value("Name").toString();
                if (title.isEmpty() || entry.value("Type") != "Application" ||
                    entry.value("Hidden").toBool() || entry.value("NoDisplay").toBool())
                    continue;
                aliasList->addItem(appTitle(file, title, entry.value("Name[ar]").toString()), file);
                aliasList->setItemData(aliasList->count() - 1, entry.value("Name[ar]", title),
                                       Qt::UserRole + 1);
            }
        }
        aliasBox->parentWidget()->setEnabled(aliasList->count() > 0);
        if (!aliasList->count())
            aliasStatus->setText(
                tr2("No external applications installed.", "لا توجد تطبيقات خارجية مثبّتة."));
    });
    auto searchPane = section["search"];
    presentation(searchPane, badge("search", "#2985f8"), tr2("Search results", "نتائج البحث"),
                 tr2("Press Super + Space to search this computer.",
                     "اضغط Super + Space للبحث في هذا الكمبيوتر."));
    auto sources = group(searchPane);
    toggle(sources, "searchApps", tr2("Applications", "التطبيقات"), true);
    divider(sources);
    toggle(sources, "searchFiles",
           tr2("Documents, Downloads and Desktop", "المستندات والتنزيلات وسطح المكتب"), true);
    divider(sources);
    toggle(sources, "searchMath", tr2("Calculations", "العمليات الحسابية"), true);
    searchPane->addWidget(
        label(tr2("Turn off files to skip scanning these folders the next time you open Search.",
                  "عطّل بحث الملفات لتخطي فحص المجلدات عند فتح البحث مجددًا.")));
    links(searchPane, {"shortcuts"});
    auto view = section["appearance"];

    auto access = group(section["access"]);
    toggle(access, "reduceMotion", tr2("Reduce motion", "تقليل الحركة"));
    divider(access);
    toggle(access, "opaque", tr2("Reduce transparency", "تقليل الشفافية"));
    divider(access);
    toggle(access, "increaseContrast", tr2("Increase contrast", "زيادة التباين"));
    auto scale = new QSpinBox;
    scale->setRange(85, 135);
    scale->setSuffix("%");

    scale->setValue(qRound(prefs().value("textScale", 1.).toDouble() * 100));
    settingRow(group(section["access"]), tr2("Text size", "حجم النص"), scale);
    auto reader = panel(section["access"]);
    auto readerStatus = label("");
    reader->addWidget(readerStatus);
    auto setReader = [=](bool enable) {
        if (enable && QStandardPaths::findExecutable("orca").isEmpty()) {
            readerStatus->setText(tr2("Orca is unavailable.", "قارئ الشاشة غير متوفر."));
            return;
        }
        run(w, "systemctl", {"--user", enable ? "enable" : "disable", "--now",
                             "dana-reader.service"}, readerStatus);
    };
    push(reader, tr2("Enable screen reader", "تفعيل قارئ الشاشة"), [=] {
        setReader(true);
    })->setObjectName("readerOn");
    push(reader, tr2("Disable screen reader", "إيقاف قارئ الشاشة"), [=] {
        setReader(false);
    })->setObjectName("readerOff");
    auto vision = panel(section["access"]);
    auto visionStatus = label("");
    visionStatus->hide();
    push(vision, tr2("Open Magnifier", "فتح المكبّر"), [=] {
        if (!QProcess::startDetached(QCoreApplication::applicationDirPath() + "/dana-camera",
                                     {"--magnifier"})) {
            visionStatus->setText(tr2("Unable to open Dana Camera.", "تعذّر فتح كاميرا دانة."));
            visionStatus->show();
        } else {
            visionStatus->hide();
        }
    })->setObjectName("openMagnifier");
    vision->addWidget(visionStatus);
    links(section["access"], {"appearance", "displays"});
    QObject::connect(scale, &QSpinBox::valueChanged, w, [=](int value) {
        prefs().setValue("textScale", value / 100.);
        notifySettings();
    });
    auto dockPage = section["dock"];
    captionRow(dockPage, tr2("Dock", "الدوك"));
    auto dock = group(dockPage);
    toggle(dock, "magnify", tr2("Magnify icons under the pointer", "تكبير الأيقونات عند المرور"), true);
    divider(dock);
    toggle(dock, "hideDock", tr2("Hide when inactive", "إخفاء تلقائي"));
    auto edge = new QComboBox;
    edge->setObjectName("dockEdge");
    edge->addItem(tr2("Bottom", "أسفل"), "bottom");
    edge->addItem(tr2("Left", "يسار"), "left");
    edge->addItem(tr2("Right", "يمين"), "right");
    edge->setCurrentIndex(qMax(0, edge->findData(prefs().value("dockEdge", "bottom"))));
    divider(dock);
    settingRow(dock, tr2("Position on screen", "الموضع على الشاشة"), edge);
    QObject::connect(edge, &QComboBox::currentIndexChanged, w, [=] {
        prefs().setValue("dockEdge", edge->currentData());
        notifySettings();
    });
    dockPage->addWidget(
        label(tr2("Drag icons in the Dock to reorder them.", "اسحب أيقونات الشريط لتغيير ترتيبها.")));
    links(dockPage, {"menubar", "wallpaper", "applications"});
    // Do not enumerate every locale and installed app when opening an unrelated pane.
    auto languagePage = section["language"];
    QObject::connect(stack, &QStackedWidget::currentChanged, w, [=](int i) {
        if (i >= 0 && stack->widget(i)->objectName() == "language" && !languagePage->count())
            languagePanel(w, languagePage);
    });
    auto notice = section["notifications"];
    toggle(group(section["focus"]), "quiet", tr2("Do Not Disturb", "عدم الإزعاج"));
    toggle(group(section["datetime"]), "clock12", tr2("Use 12-hour clock", "الساعة بنظام ١٢ ساعة"),
           RegionFormats().twelveHour);
    auto keys = section["keyboard"];

    auto shortcuts = section["shortcuts"];
    captionRow(shortcuts, tr2("Apps & windows", "التطبيقات والنوافذ"));
    auto commands = group(shortcuts);
    detailRow(commands, tr2("Apps", "التطبيقات"), "Super + A");
    detailRow(commands, tr2("Search", "البحث"), "Super + Space");
    detailRow(commands, tr2("Switch windows", "تبديل النوافذ"), "Super + Tab");
    detailRow(commands, tr2("Minimize", "تصغير"), "Super + M");
    detailRow(commands, tr2("Full Screen", "ملء الشاشة"), "Ctrl + Super + F");
    detailRow(commands, tr2("Menu Bar", "شريط القائمة"), "Ctrl + F2");
    detailRow(commands, tr2("Search menu commands", "البحث في أوامر القوائم"), "Super + Shift + /");
    captionRow(shortcuts, tr2("Desktop & input", "سطح المكتب والإدخال"));
    auto desktopKeys = group(shortcuts);
    detailRow(desktopKeys, tr2("Overview", "نظرة عامة"), "Ctrl + ↑");
    detailRow(desktopKeys, tr2("Switch desktop", "تبديل سطح المكتب"), "Ctrl + ← / →");
    detailRow(desktopKeys, tr2("Change keyboard layout", "تغيير تخطيط لوحة المفاتيح"), "Ctrl + Space");
    detailRow(desktopKeys, tr2("Screen Capture", "التقاط الشاشة"), "Super + Shift + 5");
    detailRow(desktopKeys, tr2("Lock screen", "قفل الشاشة"), "Super + L");
    auto system = section["system"];
    presentation(system, glyph("Settings", 128), tr2("DanaOS", "دانة"), QSysInfo::prettyProductName());
    auto hardware = group(system);
    auto suiteButton = [=](QBoxLayout *parent, QString title, QString key) {
        push(parent, title, [key]{ QProcess::startDetached("dana-suite",{key}); });
    };
    suiteButton(hardware, tr2("Full system report", "تقرير النظام الكامل"), "hardware");
    suiteButton(general, tr2("Migration Assistant", "مساعد النقل"), "migration");
    suiteButton(printers, tr2("Print Center", "مركز الطباعة"), "print");
    suiteButton(vision, tr2("Voice and accessibility", "النطق وإعدادات القارئ"), "reader");
    suiteButton(section["displays"], tr2("Color profiles", "ملفات الألوان"), "profiles");
    suiteButton(section["sound"], tr2("Audio and MIDI", "الصوت وMIDI"), "midi");
    suiteButton(section["bluetooth"], tr2("Send a file", "إرسال ملف"), "bluetooth");
    suiteButton(section["network"], tr2("Directory services", "خدمات الدليل"), "directory");
    detailRow(hardware, tr2("Computer name", "اسم الكمبيوتر"), QSysInfo::machineHostName());
    QFile cpu("/proc/cpuinfo");
    if (cpu.open(QIODevice::ReadOnly)) {
        auto model = QRegularExpression("(?m)^model name[^:]*:[ \\t]*([^\\n]+)")
                         .match(QString::fromUtf8(cpu.read(16384)))
                         .captured(1)
                         .trimmed();
        if (!model.isEmpty())
            detailRow(hardware, tr2("Processor", "المعالج"), model);
    }
    detailRow(hardware, tr2("Architecture", "المعمارية"), QSysInfo::currentCpuArchitecture());
    QFile mem("/proc/meminfo");
    if (mem.open(QIODevice::ReadOnly)) {
        auto kib = mem.readLine().simplified().split(' ').value(1).toLongLong();
        if (kib > 0)
            detailRow(hardware, tr2("Memory", "الذاكرة"), QLocale().formattedDataSize(kib * 1024));
    }
    auto software = group(system);
    detailRow(software, tr2("Kernel", "النواة"),
              QSysInfo::kernelType() + " " + QSysInfo::kernelVersion());
    detailRow(software, tr2("Desktop", "سطح المكتب"),
              "DanaKit  ·  Qt " + QString(qVersion()) + "  ·  " + qApp->platformName());
    for (auto screen : qApp->screens())
        detailRow(software, screen->name().isEmpty() ? tr2("Display", "الشاشة") : screen->name(),
                  QString("%1 × %2   ·   %3×")
                      .arg(screen->size().width())
                      .arg(screen->size().height())
                      .arg(screen->devicePixelRatio()));
    links(system, {"devices", "storage", "updates"});
    auto welcome = section["welcome"];
    presentation(welcome, glyph("Apps", 128), tr2("Welcome to DanaOS", "مرحبًا بك في دانة"),
                 tr2("Choose your language and appearance.", "اختر لغة الواجهة ومظهرها."));
    auto onboarding = group(welcome);
    auto intro = label(tr2("Set up your desktop. You can change these choices later in Settings.",
                           "خصّص سطح المكتب. يمكنك تغيير اختياراتك لاحقًا من الإعدادات."));
    welcome->addWidget(intro);
    auto language = new QComboBox;
    language->addItems({"English", "العربية"});
    language->setCurrentIndex(prefs().value("arabic", rtl()).toBool() ? 1 : 0);
    settingRow(onboarding, tr2("Language", "اللغة"), language);
    divider(onboarding);
    auto mode = new QComboBox;
    mode->addItems({tr2("Light", "فاتح"), tr2("Dark", "داكن"), tr2("Automatic", "تلقائي")});
    mode->setCurrentIndex(prefs().value("autoAppearance").toBool() ? 2 : int(dark()));
    settingRow(onboarding, tr2("Appearance", "المظهر"), mode);
    welcome->addWidget(label(
        tr2("Super + A opens Apps. Super + L locks the screen. Control + Space switches keyboards.",
            "Super + A يفتح التطبيقات. Super + L يقفل الشاشة. Control + Space يبدّل لوحة المفاتيح.")));
    if (QFileInfo("/run/live/medium").isDir()) {
        auto openInstaller = [] {
            auto setup = installWindow();
            setup->setAttribute(Qt::WA_DeleteOnClose);
            setup->show();
        };
        push(welcome, tr2("Install DanaOS…", "تثبيت دانة…"), openInstaller);
        push(general, tr2("Install DanaOS…", "تثبيت دانة…"), openInstaller);
    }
    auto finish = push(welcome, tr2("Save and finish", "حفظ وإنهاء"), [=] {
        auto cfg = prefs();
        cfg.setValue("autoAppearance", mode->currentIndex() == 2);
        cfg.setValue("dark", mode->currentIndex() == 1);
        cfg.setValue("arabic", language->currentIndex() == 1);
        cfg.setValue("preferredLanguages", preferredLanguages(cfg));
        cfg.sync();
        auto dir = QStandardPaths::writableLocation(QStandardPaths::GenericStateLocation) + "/danaos";
        QSaveFile done(dir + "/welcome-done");
        if (cfg.status() != QSettings::NoError || !QDir().mkpath(dir) ||
            !done.open(QIODevice::WriteOnly) || !done.commit()) {
            intro->setText(tr2("Could not save preferences", "تعذّر حفظ التفضيلات"));
            return;
        }
        notifySettings();
        w->close();
    });
    finish->setDefault(true);
    finish->setObjectName("welcomeFinish");
    auto device = panel(section["devices"]);
    auto dimensions = label("");
    device->addWidget(dimensions);
    QObject::connect(stack, &QStackedWidget::currentChanged, w, [=](int page) {
        if (page < 0 || stack->widget(page)->objectName() != "devices")
            return;
        RegionFormats formats;
        QStringList info;
        auto mm = w->screen()->physicalSize();
        if (mm.isValid() && mm.width() > 0 && mm.height() > 0)
            info << tr2("Display size", "أبعاد الشاشة") + "   " + formats.length(mm.width()) + " × " +
                        formats.length(mm.height());
        QDir thermal("/sys/class/thermal");
        for (const auto &zone : thermal.entryList({"thermal_zone*"}, QDir::Dirs)) {
            QFile name(thermal.filePath(zone + "/type")), temp(thermal.filePath(zone + "/temp"));
            if (!name.open(QIODevice::ReadOnly) || !temp.open(QIODevice::ReadOnly))
                continue;
            if (!QSet<QByteArray>{"x86_pkg_temp", "cpu-thermal", "cpu_thermal"}.contains(
                    name.readLine().trimmed()))
                continue;
            bool ok = false;
            auto value = temp.readLine().trimmed().toInt(&ok);
            if (ok) {
                info << tr2("CPU temperature", "حرارة المعالج") + "   " +
                            formats.degrees(value / 1000.0);
                break;
            }
        }
        dimensions->setText(info.join("     "));
        dimensions->setVisible(!info.isEmpty());
    });
    auto deviceRows = new QGridLayout;
    device->addLayout(deviceRows);
    auto details = new QPlainTextEdit;
    details->setReadOnly(true);
    details->setPlaceholderText(tr2("Device information appears here.", "ستظهر معلومات الأجهزة هنا."));
    details->setFrameShape(QFrame::NoFrame);
    device->addWidget(details, 1);
    auto hwStatus = label("");
    device->addWidget(hwStatus);
    auto inspect = [=](QString program, QStringList args) {
        run(w, program, args, hwStatus, [=](bool ok, QString result) {
            details->setPlainText(result);
            hwStatus->setText(ok ? tr2("Done", "تم") : tr2("Service unavailable", "الخدمة غير متاحة"));
        });
    };
    auto toolButton = [&](int index, QString title, QString program, QStringList args) {
        auto b = new QPushButton(title);
        deviceRows->addWidget(b, index / 2, index % 2);
        b->setEnabled(!QStandardPaths::findExecutable(program).isEmpty());
        QObject::connect(b, &QPushButton::clicked, w, [=] { inspect(program, args); });
    };
    toolButton(0, tr2("Wi-Fi networks", "شبكات Wi-Fi"), "nmcli", {"device", "wifi", "list"});
    toolButton(1, tr2("Connections", "الاتصالات"), "nmcli", {"connection", "show", "--active"});
    toolButton(2, tr2("Paired devices", "الأجهزة المقترنة"), "bluetoothctl", {"devices", "Paired"});
    toolButton(3, tr2("Sound devices", "أجهزة الصوت"), "wpctl", {"status"});
    toolButton(4, tr2("Battery", "البطارية"), "upower", {"-d"});
    toolButton(5, tr2("Displays", "الشاشات"), "wlr-randr", {});
    auto drivers = new QPushButton(tr2("Drivers & sleep modes", "التعريفات وأوضاع السكون"));
    drivers->setObjectName("deviceDrivers");
    deviceRows->addWidget(drivers, 3, 0);
    auto firmware = new QPushButton(tr2("Check Firmware…", "فحص حزم الأجهزة…"));
    firmware->setObjectName("deviceFirmware");
    deviceRows->addWidget(firmware, 3, 1);
    QObject::connect(firmware, &QPushButton::clicked, w, [=] {
        details->setPlainText(driverReport());
        firmwareCheck(w, hwStatus, details, firmware);
    });
    QObject::connect(drivers, &QPushButton::clicked, w, [=] {
        details->setPlainText(driverReport());
        hwStatus->setText(tr2("Driver names show the active kernel bindings.",
                              "تظهر أسماء التعريفات التي يستخدمها الجهاز حاليًا."));
    });
    // Lists contain display names only. Operations use validated stable IDs.
    auto picker = [=](QString name, bool wifi) {
        auto list = new QComboBox;
        list->setObjectName(name);
        list->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        list->setMinimumContentsLength(10);
        list->setAccessibleName(wifi ? tr2("Saved connections", "الاتصالات المحفوظة")
                                     : tr2("Paired devices", "الأجهزة المقترنة"));
        list->setPlaceholderText(list->accessibleName());
        auto page = wifi ? section["network"] : section["bluetooth"];
        captionRow(page, list->accessibleName());
        auto tab = panel(page);
        list->setPlaceholderText(tr2("Choose…", "اختر…"));
        tab->addWidget(list);
        auto hwStatus = label("");
        auto actions = new QWidget;
        auto row = new QHBoxLayout(actions);
        row->setContentsMargins(0, 0, 0, 0);
        tab->addWidget(actions);
        tab->addWidget(hwStatus);
        auto tool = wifi ? QString("nmcli") : QString("bluetoothctl");
        auto load = button("↻", tr2("Refresh", "تحديث"));
        row->addWidget(load);
        auto reload = [=] {
            list->clear();
            load->setEnabled(false);
            if (!wifi && QDir("/sys/class/bluetooth").entryList({"hci*"}, QDir::Dirs).isEmpty()) {
                hwStatus->setText(tr2("No Bluetooth adapter detected.", "لم يُكتشف محوّل بلوتوث."));
                load->setEnabled(true);
                return;
            }
            auto args =
                wifi ? QStringList{"-t", "--escape", "no", "-f", "UUID,NAME", "connection", "show"}
                     : QStringList{"devices", "Paired"};
            run(w, tool, args, hwStatus, [=](bool ok, QString output) {
                load->setEnabled(true);
                if (!ok) {
                    hwStatus->setText(tr2("Device service unavailable", "خدمة الأجهزة غير متاحة"));
                    return;
                }
                QRegularExpression pattern(
                    wifi ? "^([0-9a-fA-F]{8}-(?:[0-9a-fA-F]{4}-){3}[0-9a-fA-F]{12}):(.+)$"
                         : "^Device ((?:[0-9a-fA-F]{2}:){5}[0-9a-fA-F]{2}) (.+)$");
                for (auto line : output.split('\n')) {
                    auto m = pattern.match(line);
                    if (m.hasMatch())
                        list->addItem(m.captured(2), m.captured(1));
                }
                if (list->count())
                    list->setCurrentIndex(0);
                hwStatus->setText(list->count()
                                      ? tr2("Choose a connection", "اختر اتصالًا")
                                      : tr2("No saved devices found", "لا توجد أجهزة محفوظة"));
            });
        };
        QObject::connect(load, &QToolButton::clicked, w, reload);
        auto go = push(row, tr2("Connect", "اتصال"), [=] {
            auto id = list->currentData().toString();
            if (id.isEmpty())
                return;
            run(w, tool,
                wifi ? QStringList{"--wait", "20", "connection", "up", "uuid", id}
                     : QStringList{"connect", id},
                hwStatus);
        });
        auto down = push(row, tr2("Disconnect", "قطع"), [=] {
            auto id = list->currentData().toString();
            if (id.isEmpty() ||
                QMessageBox::question(w, list->accessibleName(),
                                      tr2("Disconnect this device?", "قطع الاتصال بهذا الجهاز؟"),
                                      QMessageBox::Yes | QMessageBox::No,
                                      QMessageBox::No) != QMessageBox::Yes)
                return;
            run(w, tool,
                wifi ? QStringList{"--wait", "15", "connection", "down", "uuid", id}
                     : QStringList{"disconnect", id},
                hwStatus);
        });
        go->setEnabled(false);
        down->setEnabled(false);
        QObject::connect(list, &QComboBox::currentIndexChanged, w, [=](int i) {
            go->setEnabled(i >= 0);
            down->setEnabled(i >= 0);
        });
        actions->setEnabled(!QStandardPaths::findExecutable(tool).isEmpty());
        load->setObjectName(name + "Refresh");
    };
    picker("networkProfiles", true);
    picker("pairedDevices", false);
    auto refreshPower = powerPanel(w, section["power"]);
    auto power = panel(section["power"]);
    auto powerStatus = label("");
    auto modeRow = new QHBoxLayout;
    const bool havePower = !QStandardPaths::findExecutable("powerprofilesctl").isEmpty();
    power->addWidget(label(tr2("Power profile", "وضع الطاقة")));
    auto profileNow = [=] {
        if (!havePower) {
            powerStatus->setText(tr2("Power profiles are unavailable on this computer.",
                                     "أوضاع الطاقة غير متاحة على هذا الكمبيوتر."));
            return;
        }
        run(w, "powerprofilesctl", {"get"}, powerStatus, [=](bool ok, QString mode) {
            auto name = mode == "balanced"      ? tr2("Balanced", "متوازن")
                        : mode == "power-saver" ? tr2("Save power", "توفير الطاقة")
                                                : tr2("Performance", "الأداء");
            bool known = ok && QStringList{"balanced", "power-saver", "performance"}.contains(mode);
            powerStatus->setText(known ? tr2("Current profile · ", "الوضع الحالي · ") + name
                                       : tr2("Power service unavailable", "خدمة الطاقة غير متاحة"));
        });
    };
    power->addLayout(modeRow);
    for (QString mode : {"power-saver", "balanced", "performance"}) {
        auto title = mode == "power-saver" ? tr2("Save power", "توفير الطاقة")
                     : mode == "balanced"  ? tr2("Balanced", "متوازن")
                                           : tr2("Performance", "الأداء");
        auto btn = push(modeRow, title, [=] {
            run(w, "powerprofilesctl", {"set", mode}, powerStatus, [=](bool ok, QString) {
                if (ok)
                    profileNow();
                else
                    powerStatus->setText(tr2("This profile is unavailable.", "هذا الوضع غير متاح."));
            });
        });
        btn->setEnabled(havePower);
    }
    power->addWidget(powerStatus);
    links(section["power"], {"lock", "devices"});
    auto sound = section["sound"];
    auto display = section["displays"];
    auto displays = new QComboBox;
    displays->setObjectName("displayList");
    display->addWidget(new DisplayArrangement(displays));
    auto modes = new QComboBox;
    auto scaleOutput = new QDoubleSpinBox;
    displays->setPlaceholderText(tr2("No output", "لا توجد شاشة"));
    modes->setPlaceholderText("—");
    scaleOutput->setRange(.5, 4);
    scaleOutput->setSingleStep(.25);
    scaleOutput->setValue(1);
    scaleOutput->setSuffix("×");
    auto displaySettings = group(display);
    settingRow(displaySettings, tr2("Display", "الشاشة"), displays);
    divider(displaySettings);
    settingRow(displaySettings, tr2("Resolution", "الدقة"), modes);
    auto rotation = new QComboBox;
    rotation->setObjectName("screenTransform");
    rotation->setAccessibleName(tr2("Rotation", "تدوير الشاشة"));
    for (auto turn : QStringList{"normal", "90", "180", "270", "flipped", "flipped-90", "flipped-180",
                                 "flipped-270"}) {
        auto angle = turn.section('-', -1).toInt();
        auto text = turn.startsWith("flipped") ? tr2("Mirrored", "معكوس") : tr2("Rotation", "تدوير");
        rotation->addItem(text + "  " + QString::number(angle) + "°", turn);
    }
    divider(displaySettings);
    settingRow(displaySettings, tr2("Rotation", "التدوير"), rotation);
    divider(displaySettings);
    settingRow(displaySettings, tr2("Scale", "التحجيم"), scaleOutput);
    captionRow(display, tr2("Arrangement", "الترتيب"));
    auto coords = new QHBoxLayout;
    display->addLayout(coords);
    auto coordinate = [=](QString name, QString axis) {
        auto c = new QSpinBox;
        c->setObjectName(name);
        c->setRange(-65535, 65535);
        c->setPrefix(axis + "  ");
        c->setAccessibleName(axis);
        coords->addWidget(c);
        return c;
    };
    auto x = coordinate("screenX", tr2("Horizontal", "أفقي"));
    auto y = coordinate("screenY", tr2("Vertical", "عمودي"));
    auto displayStatus = label("");
    display->addWidget(displayStatus);
    auto load = [=] {
        run(w, "wlr-randr", {"--json"}, displayStatus, [=](bool ok, QString result) {
            displays->clear();
            modes->clear();
            if (!ok) {
                displayStatus->setText(
                    tr2("Could not read display settings.", "تعذّرت قراءة إعدادات الشاشات."));
                return;
            }
            for (auto raw : QJsonDocument::fromJson(result.toUtf8()).array()) {
                auto info = raw.toObject();
                if (info["enabled"].toBool())
                    displays->addItem(info["name"].toString(), info);
            }
            if (displays->count())
                displays->setCurrentIndex(0);
            displayStatus->setText(tr2("Changes revert in 15 seconds unless confirmed.",
                                       "تعود الإعدادات السابقة بعد ١٥ ثانية إن لم تؤكّدها."));
        });
    };
    QObject::connect(displays, &QComboBox::currentIndexChanged, w, [=] {
        modes->clear();
        auto info = displays->currentData().toJsonObject();
        auto position = info["position"].toObject();
        x->setValue(position["x"].toInt());
        y->setValue(position["y"].toInt());
        rotation->setCurrentIndex(rotation->findData(info["transform"].toString("normal")));
        scaleOutput->setValue(info["scale"].toDouble(1));
        for (auto raw : info["modes"].toArray()) {
            auto mode = raw.toObject();
            auto text = QString("%1x%2").arg(mode["width"].toInt()).arg(mode["height"].toInt());
            if (mode["refresh"].toDouble() > 0)
                text += "@" + QString::number(mode["refresh"].toDouble(), 'f', 3) + "Hz";
            modes->addItem(text, mode["current"].toBool());
            if (mode["current"].toBool())
                modes->setCurrentIndex(modes->count() - 1);
        }
    });
    auto scanScreens = push(display, tr2("Read displays", "تحديث الشاشات"), load);
    auto changeScreen = push(display, tr2("Try display settings", "تجربة إعدادات العرض"), [] {});
    QObject::connect(changeScreen, &QPushButton::clicked, w, [=] {
        const auto before = displays->currentData().toJsonObject();
        if (modes->findData(true) < 0 || modes->currentIndex() < 0 || rotation->currentIndex() < 0)
            return;
        QJsonObject desired{{"mode", modes->currentText()},
                            {"scale", scaleOutput->value()},
                            {"x", x->value()},
                            {"y", y->value()},
                            {"transform", rotation->currentData().toString()}};
        auto json = [](QJsonObject object) {
            return QString::fromUtf8(QJsonDocument(object).toJson(QJsonDocument::Compact));
        };
        // No QObject parent: destroying Settings must close stdin, not kill the watchdog.
        auto guard = new QProcess;
        guard->setUnixProcessParameters(QProcess::UnixProcessFlag::CreateNewSession);
        auto question =
            new QMessageBox(QMessageBox::Question, tr2("DanaOS", "دانة"),
                            tr2("Keep these display settings? They revert in 15 seconds.",
                                "الاحتفاظ بإعدادات الشاشة؟ سيعود العرض السابق خلال ١٥ ثانية."),
                            QMessageBox::Yes | QMessageBox::No, w);
        question->setDefaultButton(QMessageBox::No);
        displayStatus->setText(tr2("Testing display…", "جارٍ تجربة العرض…"));
        display->parentWidget()->setDisabled(true);
        QObject::connect(guard, &QProcess::readyReadStandardOutput, question, [=] {
            if (guard->canReadLine() && guard->readLine() == "APPLIED\n")
                question->open();
        });
        QObject::connect(question, &QDialog::finished, guard, [=](int result) {
            if (guard->state() == QProcess::Running) {
                guard->write(result == QMessageBox::Yes ? "K" : "R");
                guard->closeWriteChannel();
            }
        });
        QObject::connect(w, &QObject::destroyed, guard, &QProcess::closeWriteChannel);
        auto done = [=](bool ok) {
            question->hide();
            question->deleteLater();
            display->parentWidget()->setEnabled(true);
            if (ok)
                load();
            else
                displayStatus->setText(tr2("Display trial failed. Read displays again before retrying.",
                                           "تعذرت تجربة العرض. حدّث الشاشات قبل المحاولة مجددًا."));
        };
        QObject::connect(guard, &QProcess::finished, w, [=](int code, QProcess::ExitStatus status) {
            done(code == 0 && status == QProcess::NormalExit);
        });
        QObject::connect(guard, &QProcess::finished, guard, &QObject::deleteLater);
        QObject::connect(guard, &QProcess::errorOccurred, w, [=](auto error) {
            if (error == QProcess::FailedToStart) {
                done(false);
                guard->deleteLater();
            }
        });
        guard->start("/usr/libexec/danaos/dana-display", {json(before), json(desired)});
    });
    scanScreens->setEnabled(qApp->platformName() == "wayland" &&
                            !QStandardPaths::findExecutable("wlr-randr").isEmpty());
    if (!scanScreens->isEnabled()) {
        displayStatus->setText(tr2("To adjust displays, open Settings in a DanaOS Wayland session.",
                                   "لتعديل الشاشات افتح الإعدادات في جلسة دانة على Wayland."));
        displaySettings->parentWidget()->setDisabled(true);
        x->setEnabled(false);
        y->setEnabled(false);
    }
    changeScreen->setObjectName("tryDisplay");
    changeScreen->setEnabled(scanScreens->isEnabled() &&
                             QFileInfo("/usr/libexec/danaos/dana-display").isExecutable());
    QObject::connect(stack, &QStackedWidget::currentChanged, w, [=](int pageIndex) {
        if (pageIndex >= 0 && stack->widget(pageIndex)->objectName() == "displays" &&
            scanScreens->isEnabled())
            load();
    });
    auto account = section["accounts"];
    presentation(account, badge("person", "#8395ba"), qEnvironmentVariable("USER"), QDir::homePath());
    auto accounts = new QComboBox;
    accounts->setObjectName("accountList");
    accounts->setAccessibleName(tr2("Local accounts", "الحسابات المحلية"));
    account->addWidget(accounts);
    auto readUsers = [=] {
        QSignalBlocker rebuilding(accounts);
        accounts->clear();
        QFile file("/etc/passwd");
        if (!file.open(QIODevice::ReadOnly))
            return;
        while (!file.atEnd()) {
            auto fields = file.readLine().trimmed().split(':');
            if (fields.size() != 7)
                continue;
            auto id = fields[2].toUInt();
            if (id < 1000 || id >= 65534 || fields[6].endsWith("nologin") ||
                fields[6].endsWith("/false"))
                continue;
            auto name = QString::fromUtf8(fields[0]);
            accounts->addItem(name + "   ·   " + QString::fromUtf8(fields[5]), name);
        }
        accounts->setCurrentIndex(accounts->findData(qEnvironmentVariable("USER")));
    };
    auto changes = new QFileSystemWatcher({"/etc/passwd"}, w);
    QObject::connect(changes, &QFileSystemWatcher::fileChanged, w, [=] {
        readUsers();
        if (changes->files().isEmpty())
            changes->addPath("/etc/passwd");
    });
    readUsers();
    auto accountStatus = label("");
    QObject::connect(accounts, &QComboBox::currentIndexChanged, w, [=](int) {
        auto id = accounts->currentData().toString();
        if (!id.isEmpty())
            run(w, "id", {"-nG", "--", id}, accountStatus);
    });
    accountPanel(w, account, accountStatus, readUsers);
    account->addWidget(accountStatus);
    links(account, {"services"});
    auto profile = new QComboBox;
    profile->addItems({"us,ara", "ara,us", "us", "ara", "us,fr", "us,de", "us,es", "us,tr"});
    profile->setCurrentText(prefs().value("keymap", "us,ara").toString());
    settingRow(group(keys), tr2("Keyboard layouts", "تخطيطات لوحة المفاتيح"), profile);
    auto applied = label("");
    push(keys, tr2("Apply keyboard layouts", "تطبيق تخطيطات لوحة المفاتيح"), [=] {
        auto file = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) +
                    "/danaos/keyboard";
        QDir().mkpath(QFileInfo(file).absolutePath());
        QSaveFile cfg(file);
        auto data = profile->currentText().toLatin1() + "\n";
        if (!cfg.open(QIODevice::WriteOnly) || cfg.write(data) != data.size() || !cfg.commit()) {
            applied->setText(cfg.errorString());
            return;
        }
        prefs().setValue("keymap", profile->currentText());
        run(w, "dana-keymap", {}, applied);
    });
    keys->addWidget(applied);
    links(keys, {"shortcuts", "language"});
    connectionsPanel(w, section["network"]);
    captionRow(section["bluetooth"], tr2("New device", "جهاز جديد"));
    bluetoothPanel(w, panel(section["bluetooth"]));
    auto scanBluetooth = w->findChild<QPushButton *>("scanBluetooth");
    auto btReady = [] {
        return !QStandardPaths::findExecutable("bluetoothctl").isEmpty() &&
               !QDir("/sys/class/bluetooth").entryList({"hci*"}, QDir::Dirs).isEmpty();
    };
    scanBluetooth->setEnabled(btReady());
    auto refreshWifi = wirelessPanel(w, section["wifi"]);
    links(section["wifi"], {"network", "devices"});
    auto radios = panel(section["bluetooth"]);
    auto btStatus = label("");
    auto btActions = new QHBoxLayout;
    radios->addLayout(btActions);
    radios->addWidget(btStatus);
    for (auto active : {true, false}) {
        auto b = push(btActions,
                      active ? tr2("Turn Bluetooth on", "تشغيل البلوتوث")
                             : tr2("Turn Bluetooth off", "إيقاف البلوتوث"),
                      [=] { run(w, "bluetoothctl", {"power", active ? "on" : "off"}, btStatus); });
        b->setEnabled(btReady());
    }
    auto storage = section["storage"];
    captionRow(storage, tr2("Mounted volumes", "وحدات التخزين المركّبة"), "Disks");
    auto drives = group(storage);
    auto usage = [=] {
        while (drives->count()) {
            auto item = drives->takeAt(0);
            delete item->widget();
            delete item;
        }
        for (auto v : QStorageInfo::mountedVolumes()) {
            auto root = v.rootPath();
            if (!v.isValid() || !v.isReady() || v.bytesTotal() <= 0 ||
                !(root == "/" || root == "/home" || root.startsWith("/media/") ||
                  root.startsWith("/run/media/")))
                continue;
            auto bar = new QProgressBar;
            bar->setRange(0, 100);
            bar->setValue(qRound(100 * (1. - double(v.bytesAvailable()) / v.bytesTotal())));
            bar->setTextVisible(false);
            bar->setFixedHeight(11);
            auto labelText = label(root + "   ·   " + QLocale().formattedDataSize(v.bytesAvailable()) +
                                   tr2(" available of ", " متاحة من ") +
                                   QLocale().formattedDataSize(v.bytesTotal()));
            labelText->setMargin(10);
            drives->addWidget(labelText);
            drives->addWidget(bar);
        }
    };
    push(storage, tr2("Refresh storage", "تحديث التخزين"), usage);
    push(storage, tr2("Disk Utility", "أداة الأقراص"),
         [] { QProcess::startDetached("dana-disks", {}); });
    auto updates = section["updates"];
    presentation(updates, glyph("Software", 128), tr2("Software Update", "تحديث البرامج"),
                 tr2("System packages and applications", "حزم النظام والتطبيقات"));
    updatePanel(w, updates);
    updates->addWidget(label(secureBootText()));
    auto time = panel(section["datetime"]);
    auto now = label("");
    now->setStyleSheet("font-size:18px;font-weight:600;padding:16px;");
    now->setAlignment(Qt::AlignCenter);
    time->addWidget(now);
    auto clock = new QTimer(w);
    auto tick = [=] {
        now->setText(RegionFormats().dateTime(QDateTime::currentDateTime()));
    };
    QObject::connect(clock, &QTimer::timeout, w, tick);
    clock->start(1000);
    tick();
    auto stamp = label("");
    time->addWidget(stamp);
    auto zone = timeZoneSelector(QString::fromUtf8(QTimeZone::systemTimeZoneId()));
    time->addWidget(zone);
    auto setClock = [=](QStringList args) {
        run(w, "timedatectl", args, stamp, [=](bool ok, QString message) {
            if (ok) {
                tick();
                stamp->setText(tr2("Time settings updated.", "تم تحديث إعدادات الوقت."));
            } else {
                stamp->setText(tr2("Time settings could not be changed.", "تعذّر تغيير إعدادات الوقت.") +
                               "\n" + message);
            }
        });
    };
    push(time, tr2("Apply time zone", "تطبيق المنطقة الزمنية"), [=] {
        setClock({"set-timezone", zone->currentData().toString()});
    })->setObjectName("applyTimeZone");
    auto sync = new QHBoxLayout;
    time->addLayout(sync);
    push(sync, tr2("Enable network time", "تفعيل المزامنة"), [=] {
        setClock({"set-ntp", "true"});
    })->setObjectName("enableNetworkTime");
    push(sync, tr2("Disable network time", "إيقاف المزامنة"), [=] {
        setClock({"set-ntp", "false"});
    });
    push(time, tr2("Check synchronization", "فحص المزامنة"),
         [=] { run(w, "timedatectl", {"status"}, stamp); });
    auto menu = group(section["menubar"]);
    toggle(menu, "menuSearch", tr2("Show Search", "إظهار البحث"), true);
    divider(menu);
    toggle(menu, "menuControl", tr2("Show Control Center", "إظهار مركز التحكم"), true);
    divider(menu);
    toggle(menu, "menuDate", tr2("Show date", "إظهار التاريخ"), true);
    links(section["menubar"], {"datetime"});
    toggle(group(notice), "showBanners", tr2("Show notification banners", "عرض لافتات الإشعارات"),
           true);
    links(notice, {"focus"});
    links(section["focus"], {"notifications"});
    auto security = section["lock"];
    captionRow(security, tr2("Automatic locking", "القفل التلقائي"));
    auto timing = group(security);
    auto lockDelay = new QComboBox;
    lockDelay->setObjectName("idleLockMinutes");
    for (int minutes : {1, 2, 5, 10}) {
        QString title = minutes == 1   ? tr2("1 minute", "دقيقة واحدة")
                        : minutes == 2 ? tr2("2 minutes", "دقيقتان")
                        : minutes == 5 ? tr2("5 minutes", "٥ دقائق")
                                       : tr2("10 minutes", "١٠ دقائق");
        lockDelay->addItem(title, minutes);
    }
    int selectedDelay = lockDelay->findData(prefs().value("idleLockMinutes", 10).toInt());
    lockDelay->setCurrentIndex(selectedDelay < 0 ? 3 : selectedDelay);
    settingRow(timing, tr2("After inactivity", "بعد الخمول"), lockDelay);
    QObject::connect(lockDelay, &QComboBox::currentIndexChanged, w, [=] {
        auto cfg = prefs();
        cfg.setValue("idleLockMinutes", lockDelay->currentData().toInt());
        cfg.sync();
    });
    detailRow(timing, tr2("Before sleep", "قبل السكون"), tr2("Always", "دائمًا"));
    detailRow(timing, tr2("Keyboard shortcut", "اختصار لوحة المفاتيح"), "Super + L");
    auto lock = panel(security);
    auto lockStatus = label("");
    push(lock, tr2("Lock now", "قفل الآن"),
         [=] {
             if (!QProcess::startDetached("dana-lock", {}))
                 lockStatus->setText(tr2("Lock service unavailable", "خدمة القفل غير متاحة"));
         })
        ->setEnabled(qEnvironmentVariable("DANA_DESKTOP_SESSION") == "1" &&
                     !QStandardPaths::findExecutable("dana-lock").isEmpty());
    push(lock, tr2("Check automatic lock service", "فحص خدمة القفل التلقائي"),
         [=] { run(w, "systemctl", {"--user", "is-active", "dana-idle.service"}, lockStatus); });
    lock->addWidget(lockStatus);
    links(security, {"accounts", "privacy"});
    auto privacy = panel(section["privacy"]);
    auto perms = new QPlainTextEdit;
    perms->setReadOnly(true);
    perms->setPlaceholderText(tr2("Select a permission category below.", "اختر فئة أذونات أدناه."));
    perms->setFrameShape(QFrame::NoFrame);
    perms->setMaximumHeight(230);
    privacy->addWidget(perms);
    auto privStatus = label("");
    privacy->addWidget(privStatus);
    for (auto action : QStringList{"permissions", "override"}) {
        push(privacy,
             action == "permissions" ? tr2("Portal permissions", "أذونات البوابات")
                                     : tr2("User sandbox overrides", "استثناءات العزل للمستخدم"),
             [=] {
                 QStringList args{action};
                 if (action == "override")
                     args << "--user" << "--show";
                 run(w, "flatpak", args, privStatus, [=](bool ok, QString out) {
                     perms->setPlainText(
                         ok ? (out.isEmpty() ? tr2("No entries", "لا توجد أذونات مسجّلة") : out)
                            : QString());
                     privStatus->setText(
                         ok ? tr2("Current user", "المستخدم الحالي")
                            : tr2("Could not read permissions", "تعذّرت قراءة الأذونات"));
                 });
             });
    }
    links(section["privacy"], {"lock"});
    auto login = section["login"];
    login->addWidget(label(tr2("Choose which personal applications start with your next session.",
                               "اختر تطبيقات الحساب التي تبدأ مع الجلسة التالية.")));
    auto autostart =
        QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + "/danaos/login";
    auto starts = group(login);
    auto loginStatus = label("");
    login->addWidget(loginStatus);
    for (auto name : QStringList{"delver", "notes", "settings", "software", "disks"}) {
        auto key = name.left(1).toUpper() + name.mid(1);
        auto entry = new Preference(appTitle("org.danaos." + key, "Dana " + key));
        entry->setObjectName("start." + name);
        auto path = autostart + "/dana-option-" + name + ".desktop";
        auto content =
            QString("[Desktop Entry]\nName=Dana %1\nType=Application\nExec=dana-%1\nTerminal=false\n")
                .arg(name)
                .toUtf8();
        QFile existing(path);
        if (existing.exists()) {
            if (!QFileInfo(path).isSymLink() && existing.open(QIODevice::ReadOnly) &&
                existing.read(512) == content)
                entry->setChecked(true);
            else
                entry->setEnabled(false);
        }
        QObject::connect(entry, &QCheckBox::toggled, w, [=](bool enabled) {
            QFile file(path);
            bool ok = false;
            if (enabled) {
                ok = QDir().mkpath(autostart) && file.open(QIODevice::WriteOnly | QIODevice::NewOnly) &&
                     file.write(content) == content.size() && file.flush();
            } else if (!QFileInfo(path).isSymLink() && file.open(QIODevice::ReadOnly) &&
                       file.read(512) == content)
                ok = file.remove();
            if (!ok) {
                QSignalBlocker guard(entry);
                entry->setChecked(!enabled);
            }
            loginStatus->setText(ok ? tr2("Saved for next login", "حُفظ لتسجيل الدخول القادم")
                                    : tr2("Could not change this entry", "تعذّر حفظ التغيير"));
        });
        starts->addWidget(entry);
    }
    presentation(
        section["backup"], glyph("Delver", 128), tr2("Folder backups", "نسخ المجلدات"),
        tr2("Save a copy of your files as a ZIP archive.", "احفظ نسخة من ملفاتك في أرشيف ZIP."));
    auto backup = panel(section["backup"]);
    auto backupStatus = label("");
    backup->addWidget(label(tr2("Create a ZIP copy of a selected folder. Choose a destination outside "
                                "the folder. Open the archive in Delver to extract it to a new folder.",
                                "أنشئ نسخة ZIP لمجلد تختاره. احفظها خارج المجلد وافتحها في مدير "
                                "الملفات لاستخراجها إلى مجلد جديد.")));
    auto saveCopy = push(backup, tr2("Back up a folder…", "نسخ مجلد احتياطيًا…"), [=] {
        auto src = QFileInfo(QFileDialog::getExistingDirectory(w, tr2("Folder", "المجلد")))
                       .canonicalFilePath();
        if (src.isEmpty() || src == "/")
            return;
        auto to = QFileDialog::getExistingDirectory(w, tr2("Destination", "الوجهة"));
        if (to.isEmpty())
            return;
        auto dir = QFileInfo(to).canonicalFilePath();
        if (dir.isEmpty() || dir == src || dir.startsWith(src + "/")) {
            backupStatus->setText(tr2("Choose a different destination", "اختر وجهة أخرى"));
            return;
        }
        auto tmp = std::make_shared<QTemporaryDir>(dir + "/.dana-copy-XXXXXX");
        if (!tmp->isValid()) {
            backupStatus->setText(tmp->errorString());
            return;
        }
        auto file = tmp->filePath("backup.zip");
        auto out = dir + "/Dana-" + QDateTime::currentDateTime().toString("yyyyMMdd-hhmmss") + ".zip";
        run(w, "bsdtar",
            {"--format", "zip", "-cf", file, "-C", QFileInfo(src).absolutePath(), "--",
             QFileInfo(src).fileName()},
            backupStatus, [=](bool ok, QString) {
                if (ok)
                    run(w, "bsdtar", {"-tf", file}, backupStatus, [=](bool valid, QString) {
                        backupStatus->setText(valid && QFile::rename(file, out)
                                                  ? out
                                                  : tr2("Backup failed", "تعذّر النسخ الاحتياطي"));
                    });
            });
    });
    saveCopy->setEnabled(!QStandardPaths::findExecutable("bsdtar").isEmpty());
    push(backup, tr2("Open a backup location…", "فتح موقع النسخة الاحتياطية…"), [=] {
        auto dir = QFileDialog::getExistingDirectory(w);
        if (!dir.isEmpty())
            QProcess::startDetached("dana-delver", {dir});
    });
    backup->addWidget(backupStatus);
    auto schedule = group(view);
    auto autoBox = schedule->parentWidget();
    autoBox->setVisible(prefs().value("autoAppearance").toBool());
    auto startTime = new QTimeEdit(prefs().value("darkStart", QTime(19, 0)).toTime());
    auto endTime = new QTimeEdit(prefs().value("darkEnd", QTime(7, 0)).toTime());
    startTime->setObjectName("darkStart");
    endTime->setObjectName("darkEnd");
    for (auto edit : {startTime, endTime}) {
        edit->setDisplayFormat("HH:mm");
        edit->setLayoutDirection(Qt::LeftToRight);
        edit->setMinimumWidth(112);
        QObject::connect(edit, &QTimeEdit::timeChanged, w, [=](QTime time) {
            prefs().setValue(edit->objectName(), time);
            notifySettings();
        });
    }
    settingRow(schedule, tr2("Dark appearance starts", "بداية المظهر الداكن"), startTime);
    divider(schedule);
    settingRow(schedule, tr2("Light appearance starts", "بداية المظهر الفاتح"), endTime);
    auto chooseStyle = [=](QVBoxLayout *box, bool wallpaper) {
        auto line = new QHBoxLayout;
        box->insertLayout(0, line);
        auto buttons = new QButtonGroup(w);
        for (int i = 0; i < 3; ++i) {
            auto b = new QToolButton;
            b->setObjectName(QString(wallpaper ? "wallpaper." : "appearance.") + QString::number(i));
            b->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
            b->setText(i == 0   ? tr2("Light", "فاتح")
                       : i == 1 ? tr2("Dark", "داكن")
                                : tr2("Automatic", "تلقائي"));
            QPixmap preview(272, 150);
            preview.fill(Qt::transparent);
            QPainter painter(&preview);
            painter.setRenderHint(QPainter::Antialiasing);
            QPainterPath mask;
            mask.addRoundedRect(preview.rect(), 16, 16);
            painter.setClipPath(mask);
            landscape(painter, preview.rect(), i == 1);
            if (i == 2) {
                painter.setClipRect(136, 0, 136, 150, Qt::IntersectClip);
                landscape(painter, preview.rect(), true);
            }
            if (!wallpaper) {
                painter.setClipping(false);
                painter.setPen(Qt::NoPen);
                painter.setBrush(i == 0 ? QColor("#f9fbff") : QColor("#323442"));
                painter.drawRoundedRect(44, 30, 184, 99, 11, 11);
                if (i == 2) {
                    painter.save();
                    painter.setClipRect(0, 0, 136, 150);
                    painter.setBrush(QColor("#f9fbff"));
                    painter.drawRoundedRect(44, 30, 184, 99, 11, 11);
                    painter.restore();
                }
                painter.setBrush(QColor(120, 132, 149, 65));
                painter.drawRoundedRect(44, 30, 58, 99, 11, 11);
                painter.setBrush(QColor("#2188f7"));
                painter.drawRoundedRect(51, 60, 44, 11, 4, 4);
                for (int n = 0; n < 3; ++n) {
                    painter.setBrush(QColor(QStringList{"#ff615a", "#ffbd3b", "#29c841"}[n]));
                    painter.drawEllipse(53 + 10 * n, 38, 7, 7);
                    painter.setBrush(QColor(132, 145, 179, 52));
                    painter.drawRoundedRect(112, 55 + 20 * n, 103, 15, 5, 5);
                }
            }
            painter.end();
            b->setIcon(QIcon(preview));
            b->setIconSize(wallpaper ? QSize(116, 64) : QSize(137, 76));
            b->setCheckable(true);
            buttons->addButton(b, i);
            b->setChecked(i == (wallpaper ? prefs().value("wallpaper", 2).toInt()
                                : prefs().value("autoAppearance").toBool() ? 2
                                                                           : int(dark())));
            b->setStyleSheet("QToolButton{padding:7px;border:2px solid "
                             "transparent;}QToolButton:checked{border-color:palette(highlight);}");
            line->addWidget(b);
        }
        QObject::connect(buttons, &QButtonGroup::idClicked, w, [=](int i) {
            if (wallpaper)
                prefs().setValue("wallpaper", i);
            else {
                prefs().setValue("autoAppearance", i == 2);
                if (i != 2)
                    prefs().setValue("dark", i == 1);
                autoBox->setVisible(i == 2);
            }
            notifySettings();
        });
    };
    auto appearanceCard = group(view);
    view->insertWidget(0, appearanceCard->parentWidget());
    appearanceCard->setContentsMargins(10, 8, 10, 8);
    chooseStyle(appearanceCard, false);
    auto wallpaper = section["wallpaper"];
    captionRow(wallpaper, tr2("Desktop picture", "صورة سطح المكتب"));
    chooseStyle(group(wallpaper), true);
    wallpaper->addWidget(label(tr2("Automatic follows the current light or dark appearance.",
                                   "يتبع الوضع التلقائي مظهر النظام الفاتح أو الداكن.")));
    links(wallpaper, {"appearance", "displays"});
    divider(appearanceCard);
    auto swatches = [=](QBoxLayout *box, QString title, QString key) {
        auto palette = new QWidget;
        auto layout = new QHBoxLayout(palette);
        layout->setSpacing(7);
        layout->setContentsMargins(0, 1, 0, 1);
        auto family = new QButtonGroup(palette);
        const QStringList colors{"blue",   "violet", "rose", "red",
                                 "orange", "green",  "teal", "graphite"};
        const QStringList names{tr2("Blue", "أزرق"),   tr2("Violet", "بنفسجي"),  tr2("Pink", "وردي"),
                                tr2("Red", "أحمر"),    tr2("Orange", "برتقالي"), tr2("Green", "أخضر"),
                                tr2("Teal", "فيروزي"), tr2("Graphite", "رمادي")};
        for (int i = 0; i < colors.size(); ++i) {
            auto value = colors[i];
            auto b = button("", names[i]);
            b->setObjectName(key + "." + value);
            family->addButton(b);
            b->setFixedSize(26, 26);
            b->setCheckable(true);
            b->setChecked(prefs().value(key, "blue").toString() == value);
            b->setStyleSheet(
                QString(
                    "QToolButton{background:%1;border:3px solid "
                    "palette(base);border-radius:13px;padding:0;}"
                    "QToolButton:checked{border:2px solid palette(text);color:white;font-size:13px;}"
                    "QToolButton:hover,QToolButton:focus{border:1px solid palette(text);}")
                    .arg(accents[value].name()));
            auto mark = [b](bool active) { b->setText(active ? "✓" : ""); };
            mark(b->isChecked());
            QObject::connect(b, &QToolButton::toggled, b, mark);
            QObject::connect(b, &QToolButton::clicked, w, [=] {
                prefs().setValue(key, value);
                notifySettings();
                if (key == "accent")
                    exportLauncherIcons();
            });
            layout->addWidget(b);
        }
        settingRow(box, title, palette);
    };
    swatches(appearanceCard, tr2("Accent color", "لون التمييز"), "accent");
    auto choice = [=](QBoxLayout *box, QString key, QString title, QStringList names, QStringList ids) {
        auto combo = new QComboBox;
        combo->setObjectName(key);
        combo->setMinimumWidth(150);
        for (int i = 0; i < ids.size(); ++i)
            combo->addItem(names[i], ids[i]);
        combo->setCurrentIndex(qMax(0, combo->findData(prefs().value(key))));
        settingRow(box, title, combo);
        QObject::connect(combo, &QComboBox::currentIndexChanged, w, [=] {
            prefs().setValue(key, combo->currentData());
            notifySettings();
            if (key == "iconVariant")
                exportLauncherIcons();
        });
        return combo;
    };
    divider(appearanceCard);
    choice(appearanceCard, "textHighlight", tr2("Text highlight color", "لون تحديد النص"),
           {tr2("Accent color", "لون التمييز"), tr2("Blue", "أزرق"), tr2("Violet", "بنفسجي"),
            tr2("Pink", "وردي"), tr2("Red", "أحمر"), tr2("Orange", "برتقالي"), tr2("Green", "أخضر"),
            tr2("Teal", "فيروزي"), tr2("Graphite", "رمادي")},
           {"accent", "blue", "violet", "rose", "red", "orange", "green", "teal", "graphite"});
    captionRow(view, tr2("Icons & glass", "الأيقونات والزجاج"));
    auto icons = group(view);
    auto styles = new QHBoxLayout;
    styles->setContentsMargins(4, 8, 4, 7);
    icons->addLayout(styles);
    auto iconButtons = new QButtonGroup(w);
    const QStringList ids{"default", "dark", "clear", "tinted"};
    const QStringList labels{tr2("Default", "افتراضي"), tr2("Dark", "داكن"),
                             rtl() ? QStringLiteral("شفاف") : QStringLiteral("Clear"),
                             tr2("Tinted", "ملوّن")};
    for (int i = 0; i < ids.size(); ++i) {
        auto b = button(labels[i], labels[i]);
        b->setObjectName("icon." + ids[i]);
        b->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
        b->setIconSize({54, 54});
        b->setCheckable(true);
        b->setChecked(prefs().value("iconStyle", "default") == ids[i]);
        b->setStyleSheet(
            "QToolButton{padding:4px 9px;border:2px solid transparent;border-radius:14px;}"
            "QToolButton:checked{border-color:palette(highlight);background:rgba(105,142,194,22);}");
        styles->addWidget(b, 1, Qt::AlignCenter);
        iconButtons->addButton(b, i);
    }
    auto previewIcons = [=] {
        for (int i = 0; i < ids.size(); ++i)
            iconButtons->button(i)->setIcon(
                styledGlyph("Apps", 128, ids[i] == "clear" ? iconAppearance(ids[i]) : ids[i],
                            accentColor(), tintLevel()));
    };
    previewIcons();
    for (auto b : appearanceCard->parentWidget()->findChildren<QToolButton *>())
        if (b->objectName().startsWith("accent."))
            QObject::connect(b, &QToolButton::clicked, w, previewIcons);
    QObject::connect(iconButtons, &QButtonGroup::idClicked, w, [=](int i) {
        prefs().setValue("iconStyle", ids[i]);
        notifySettings();
        exportLauncherIcons();
    });
    divider(icons);
    auto intensity = new QSlider(Qt::Horizontal);
    intensity->setObjectName("glassTint");
    intensity->setRange(0, 100);
    intensity->setValue(tintLevel());
    intensity->setMinimumWidth(180);
    intensity->setToolTip(tr2("Controls the Dock, Apps and clear icons.",
                              "يتحكم في الدوك ومشغّل التطبيقات والأيقونات الشفافة."));
    settingRow(icons, tr2("Glass tint", "درجة التلوين الزجاجي"), intensity);
    auto commitTint = new QTimer(w);
    commitTint->setSingleShot(true);
    QObject::connect(commitTint, &QTimer::timeout, w, [=] {
        if (prefs().value("iconStyle") == "clear")
            exportLauncherIcons();
    });
    QObject::connect(w, &QObject::destroyed, commitTint, [=] {
        if (commitTint->isActive() && prefs().value("iconStyle") == "clear")
            exportLauncherIcons();
    });
    QObject::connect(intensity, &QSlider::valueChanged, w, [=](int n) {
        prefs().setValue("glassTint", n);
        previewIcons();
        notifySettings();
        commitTint->start(175);
    });
    divider(icons);
    swatches(icons, tr2("Folder color", "لون المجلدات"), "folderColor");
    auto variant = group(view);
    auto glassMode =
        choice(variant, "iconVariant", tr2("Clear icon appearance", "مظهر الأيقونات الشفافة"),
               {tr2("Automatic", "تلقائي"), tr2("Light", "فاتح"), tr2("Dark", "داكن")},
               {"auto", "light", "dark"});
    QObject::connect(glassMode, &QComboBox::currentIndexChanged, w, previewIcons);
    auto darkChoice = group(view);
    toggle(darkChoice, "autoDarkIcons",
           tr2("Match dark icons to system appearance", "اتباع مظهر النظام للأيقونات الداكنة"));
    QObject::connect(w->findChild<QCheckBox *>("autoDarkIcons"), &QCheckBox::toggled, w,
                     [] { exportLauncherIcons(); });
    auto showVariant = [=] {
        auto name = prefs().value("iconStyle").toString();
        variant->parentWidget()->setVisible(name == "clear");
        darkChoice->parentWidget()->setVisible(name == "dark");
    };
    showVariant();
    QObject::connect(iconButtons, &QButtonGroup::idClicked, w, showVariant);
    toggle(
        group(view), "externalIcons",
        tr2("Use system icon style for external apps", "تطبيق نمط أيقونات النظام على البرامج الخارجية"),
        true);
    toggle(group(view), "autoWindowStyle",
           tr2("Style supported apps automatically on installation",
               "تطبيق مظهر النظام تلقائيًا عند تثبيت البرامج المدعومة"), true);
    auto sidebar = new QComboBox;
    sidebar->addItems({tr2("Small", "صغير"), tr2("Medium", "متوسط"), tr2("Large", "كبير")});
    sidebar->setCurrentIndex(sidebarSize());
    settingRow(group(view), tr2("Sidebar icon size", "حجم أيقونات الشريط الجانبي"), sidebar);
    QObject::connect(sidebar, &QComboBox::currentIndexChanged, w, [=](int i) {
        prefs().setValue("sidebarSize", i);
        notifySettings();
        nav->side->setIconSize(QSize(19, 19) + QSize(3, 3) * i);
        auto css = nav->side->styleSheet();
        css.replace(QRegularExpression("height:[0-9]+px"), QString("height:%1px").arg(29 + i * 4));
        css.replace(QRegularExpression("font-size:[0-9]+px"),
                    QString("font-size:%1px").arg(qApp->font().pixelSize() + i - 1));
        nav->side->setStyleSheet(css);
    });
    toggle(group(view), "tintWindows",
           tr2("Tint windows with wallpaper colors", "تلوين النوافذ بألوان الخلفية"), true);
    captionRow(view, tr2("Scrolling", "التمرير"));
    auto scrolling = group(view);
    choice(scrolling, "scrollBars", tr2("Show scroll bars", "عرض أشرطة التمرير"),
           {tr2("Automatic", "تلقائي"), tr2("When scrolling", "عند التمرير"), tr2("Always", "دائمًا")},
           {"auto", "scroll", "always"});
    divider(scrolling);
    choice(scrolling, "scrollClick", tr2("Click in the scroll bar", "عند النقر في شريط التمرير"),
           {tr2("Next page", "الصفحة التالية"), tr2("Clicked position", "موضع النقر")},
           {"page", "position"});
    links(view, {"access", "wallpaper"});

    for (bool mic : {false, true}) {
        captionRow(sound, mic ? tr2("Input", "الإدخال") : tr2("Output", "الإخراج"));
        auto audio = group(sound);
        audio->setContentsMargins(14, 10, 14, 10);
        audio->setSpacing(6);
        auto id = mic ? "@DEFAULT_AUDIO_SOURCE@" : "@DEFAULT_AUDIO_SINK@";
        auto vol = new QSlider(Qt::Horizontal);
        vol->setObjectName(mic ? "inputVolume" : "outputVolume");
        vol->setRange(0, 100);
        vol->setEnabled(false);
        vol->setAccessibleName(mic ? tr2("Input volume", "مستوى الإدخال")
                                   : tr2("Output volume", "مستوى الإخراج"));
        auto audioStatus = label("");
        audioStatus->hide();
        auto level = label("—");
        level->setObjectName(mic ? "inputPercent" : "outputPercent");
        level->setStyleSheet("font-weight:600;color:palette(highlight);");
        auto meter = new QHBoxLayout;
        meter->addWidget(label(vol->accessibleName()), 1);
        meter->addWidget(level);
        audio->addLayout(meter);
        audio->addWidget(vol);
        auto mute = new Preference(mic ? tr2("Mute microphone", "كتم الميكروفون")
                                       : tr2("Mute speakers", "كتم السماعات"));
        mute->setObjectName(mic ? "inputMute" : "outputMute");
        mute->setEnabled(false);
        audio->addWidget(mute);
        auto read = [=] {
            const int seq = vol->property("request").toInt() + 1;
            vol->setProperty("request", seq);
            run(w, "wpctl", {"get-volume", id}, audioStatus, [=](bool ok, QString text) {
                if (seq != vol->property("request").toInt())
                    return;
                auto m = QRegularExpression("Volume: +([0-9]+(?:[.][0-9]+)?)").match(text);
                QSignalBlocker blocked(vol);
                QSignalBlocker updating(mute);
                bool available = ok && m.hasMatch();
                mute->setEnabled(available);
                vol->setEnabled(available);
                mute->setChecked(available && text.contains("[MUTED]"));
                auto percent = available ? qRound(m.captured(1).toDouble() * 100) : 0;
                vol->setValue(percent);
                level->setText(available ? QString::number(percent) + "%" : "—");
            });
        };
        QObject::connect(mute, &QCheckBox::clicked, w, [=](bool muted) {
            mute->setEnabled(false);
            run(w, "wpctl", {"set-mute", id, muted ? "1" : "0"}, audioStatus,
                [=](bool, QString) { read(); });
        });
        auto devices = new QComboBox;
        devices->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        devices->setMinimumContentsLength(10);
        devices->setObjectName(mic ? "audioSource" : "audioSink");
        devices->setAccessibleName(mic ? tr2("Input device", "جهاز الإدخال")
                                       : tr2("Output device", "جهاز الإخراج"));
        auto row = new QHBoxLayout;
        audio->addLayout(row);
        row->addWidget(devices, 1);
        auto feedback = label("");
        auto reload = [=] { loadAudioDevices(w, devices, feedback, mic); };
        push(row, tr2("Refresh", "تحديث"), [=] {
            read();
            reload();
        });
        auto use = push(row, tr2("Set default", "تعيين كافتراضي"), [=] {
            auto key = devices->currentData().toString();
            int node = devices->currentData(Qt::UserRole + 1).toInt();
            if (key.isEmpty() || node <= 0)
                return;
            run(w, "wpctl", {"inspect", QString::number(node)}, feedback,
                [=](bool ok, QString description) {
                    if (!ok || !description.contains("node.name = \"" + key + "\"")) {
                        reload();
                        return;
                    }
                    run(w, "wpctl", {"set-default", QString::number(node)}, feedback,
                        [=](bool ok, QString) {
                            if (ok)
                                read();
                        });
                });
        });
        use->setEnabled(false);
        QObject::connect(devices, &QComboBox::currentIndexChanged, use,
                         [=](int i) { use->setEnabled(i > 0); });
        audio->addWidget(feedback);
        auto delay = new QTimer(vol);
        delay->setSingleShot(true);
        delay->setInterval(220);
        QObject::connect(vol, &QSlider::valueChanged, w, [=](int v) {
            level->setText(QString::number(v) + "%");
            delay->start();
        });
        QObject::connect(delay, &QTimer::timeout, w, [=] {
            run(w, "wpctl", {"set-volume", id, QString::number(vol->value()) + "%"}, audioStatus,
                [=](bool, QString) { read(); });
        });
        QObject::connect(stack, &QStackedWidget::currentChanged, w, [=](int i) {
            if (i >= 0 && stack->widget(i)->objectName() == "sound") {
                read();
                reload();
            }
        });
    }
    for (bool touch : {false, true}) {
        auto tab = section[touch ? "trackpad" : "mouse"];
        auto choices = group(tab);
        auto status = label("");
        auto speed = new QSlider(Qt::Horizontal);
        speed->setRange(-10, 10);
        auto prefix = touch ? QString("touch") : QString("mouse");
        auto natural = new Preference(tr2("Natural scrolling", "تمرير طبيعي"));
        auto mode = new Preference(touch ? tr2("Tap to click", "النقر باللمس")
                                         : tr2("Left-handed mouse", "استخدام الماوس باليد اليسرى"));
        auto file = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) +
                    "/danaos/" + prefix;
        QFile old(file);
        mode->setChecked(touch);
        if (old.open(QIODevice::ReadOnly)) {
            auto parts = old.readLine(100).simplified().split(' ');
            if (parts.size() == 3) {
                mode->setChecked(parts[0] == "true");
                natural->setChecked(parts[1] == "true");
                speed->setValue(qRound(10 * parts[2].toDouble()));
            }
        }
        choices->addWidget(mode);
        divider(choices);
        choices->addWidget(natural);
        tab->addWidget(label(tr2("Tracking speed", "سرعة المؤشر")));
        speed->setAccessibleName(tr2("Tracking speed", "سرعة المؤشر"));
        tab->addWidget(speed);
        push(tab, tr2("Apply", "تطبيق"), [=] {
            QSaveFile cfg(file);
            auto data = QByteArray(mode->isChecked() ? "true " : "false ") +
                        (natural->isChecked() ? "true " : "false ") +
                        QByteArray::number(speed->value() / 10., 'f', 1) + "\n";
            if (!QDir().mkpath(QFileInfo(file).absolutePath()) || !cfg.open(QIODevice::WriteOnly) ||
                cfg.write(data) != data.size() || !cfg.commit()) {
                status->setText(cfg.errorString());
                return;
            }
            run(w, "dana-keymap", {}, status);
        })->setObjectName(prefix + "Apply");
        tab->addWidget(status);
    }
    QObject::connect(stack, &QStackedWidget::currentChanged, w, [=](int i) {
        if (i < 0)
            return;
        auto id = stack->widget(i)->objectName();
        if (id == "power") {
            profileNow();
            refreshPower();
        }
        if (id == "storage")
            usage();
        if (id == "wifi")
            refreshWifi();
        if (id == "bluetooth") {
            scanBluetooth->setEnabled(btReady());
            for (int j = 0; j < btActions->count(); j++)
                btActions->itemAt(j)->widget()->setEnabled(btReady());
        }
        if (id == "network" || id == "bluetooth") {
            auto reload = w->findChild<QToolButton *>(id == "network" ? "networkProfilesRefresh"
                                                                      : "pairedDevicesRefresh");
            if (reload)
                reload->click();
        }
    });
    if(page=="translate"){
        page="language";
        QTimer::singleShot(0,w,[=]{if(auto b=w->findChild<QPushButton *>("openTranslate"))b->click();});
    }
    nav->open(page);
    return w;
}
} // namespace DK
