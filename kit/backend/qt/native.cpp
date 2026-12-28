#include "native.hpp"
#include "texttools.hpp"
#include "../../languages.hpp"
#include "appearance.hpp"
#include "labels.hpp"
namespace DK {
static QPointer<Frame> last;
Frame *current() {
    return last.data();
}
QColor surface() {
    return dark() ? QColor("#252733") : QColor("#f7f7fa");
}
// Only shared appearance keys cross the boundary between the two DanaKit ABIs.
static QString themeFile() {
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) +
           "/danaos/settings.json";
}
static void shareAppearance(bool import) {
    QFile input(themeFile());
    QJsonObject data;
    if (input.exists()) {
        if (!input.open(QIODevice::ReadOnly))
            return;
        auto doc = QJsonDocument::fromJson(input.readAll());
        if (!doc.isObject())
            return;
        data = doc.object();
    }
    auto cfg = prefs();
    for (QString key : {"dark", "arabic", "opaque", "reduceMotion", "textScale", "increaseContrast"}) {
        QString legacy = key == "dark"     ? "appearance"
                         : key == "arabic" ? "language"
                         : key == "opaque" ? "reduceTransparency"
                                           : key;
        if (import) {
            if (cfg.contains(key) || !data.contains(legacy))
                continue;
            auto value = data.value(legacy);
            if (key == "dark" && (value == "light" || value == "dark"))
                cfg.setValue(key, value == "dark");
            else if (key == "arabic" && value.isString())
                cfg.setValue(key, value.toString().startsWith("ar"));
            else if (key == "textScale" && value.isDouble())
                cfg.setValue(key, qBound(.85, value.toDouble(), 1.35));
            else if (value.isBool())
                cfg.setValue(key, value.toBool());
        } else if (cfg.contains(key)) {
            auto value = cfg.value(key);
            if (key == "dark")
                data[legacy] = value.toBool() ? "dark" : "light";
            else if (key == "arabic")
                data[legacy] = value.toBool() ? "ar" : "en";
            else if (key == "textScale")
                data[legacy] = value.toDouble();
            else
                data[legacy] = value.toBool();
        }
    }
    if (import && !cfg.contains("glassTint") && data["glassTint"].isDouble())
        cfg.setValue("glassTint", qBound(0, qRound(data["glassTint"].toDouble() * 100), 100));
    if (!import) {
        if (cfg.contains("glassTint"))
            data["glassTint"] = tintLevel() / 100.;
        if (cfg.contains("arabicAppNames"))
            data["arabicAppNames"] =
                QJsonArray::fromStringList(cfg.value("arabicAppNames").toStringList());
        if (cfg.contains("appsList"))
            data["appsList"] = cfg.value("appsList").toBool();
    }
    if (import || !QDir().mkpath(QFileInfo(input).absolutePath()))
        return;
    QSaveFile out(themeFile());
    auto bytes = QJsonDocument(data).toJson();
    if (out.open(QIODevice::WriteOnly) && out.write(bytes) == bytes.size())
        out.commit();
}
class DesktopStyle : public QProxyStyle {
  public:
    DesktopStyle() : QProxyStyle("Fusion") {}
    int styleHint(StyleHint hint, const QStyleOption *opt, const QWidget *widget,
                  QStyleHintReturn *ret) const override {
        if (hint == SH_ScrollBar_LeftClickAbsolutePosition)
            return (prefs().value("scrollClick").toString() == "position") !=
                   QApplication::keyboardModifiers().testFlag(Qt::AltModifier);
        return QProxyStyle::styleHint(hint, opt, widget, ret);
    }
};
// Keep the scrollbar available to keyboard and pointer users even while its
// handle is hidden. Avoid changing the geometry of the scroll viewport.
class ScrollVisibility : public QObject {
    bool transient = false;
    void reveal(QScrollBar *bar) {
        auto fx =
            bar->findChild<QGraphicsOpacityEffect *>("scrollVisibility", Qt::FindDirectChildrenOnly);
        if (!transient) {
            if (fx)
                bar->setGraphicsEffect(nullptr);
            return;
        }
        if (!fx) {
            if (bar->graphicsEffect())
                return;
            fx = new QGraphicsOpacityEffect(bar);
            fx->setObjectName("scrollVisibility");
            bar->setGraphicsEffect(fx);
            auto timer = new QTimer(fx);
            timer->setSingleShot(true);
            timer->setInterval(1050);
            connect(timer, &QTimer::timeout, bar, [bar, fx] {
                if (!bar->underMouse() && !bar->hasFocus() && !bar->isSliderDown())
                    fx->setOpacity(0);
            });
            connect(bar, &QScrollBar::valueChanged, fx, [this, bar] { reveal(bar); });
        }
        fx->setOpacity(1);
        fx->findChild<QTimer *>()->start();
    }

  public:
    using QObject::QObject;
    void reload() {
        auto cfg = prefs();
        auto mode = cfg.value("scrollBars", "auto").toString();
        bool touch = false;
        for (auto device : QInputDevice::devices())
            if (device->type() == QInputDevice::DeviceType::TouchPad)
                touch = true;
        transient =
            !cfg.value("increaseContrast").toBool() && (mode == "scroll" || (mode == "auto" && touch));
        for (auto widget : QApplication::allWidgets())
            if (auto bar = qobject_cast<QScrollBar *>(widget))
                reveal(bar);
    }
    bool eventFilter(QObject *obj, QEvent *event) override {
        if (transient &&
            (event->type() == QEvent::Show || event->type() == QEvent::Enter ||
             event->type() == QEvent::Leave || event->type() == QEvent::FocusIn ||
             event->type() == QEvent::FocusOut || event->type() == QEvent::MouseButtonRelease))
            if (auto bar = qobject_cast<QScrollBar *>(obj))
                reveal(bar);
        return false;
    }
};
static QPointer<ScrollVisibility> scrollVisibility;
class ArabicDialogs final : public QTranslator {
  public:
    using QTranslator::QTranslator;
    bool isEmpty() const override { return false; }
    QString translate(const char *context, const char *source, const char *, int) const override {
        if (!rtl() || !source || !context || context[0] != 'Q')
            return {};
        static const QHash<QString,QString> translations{
            {"OK","موافق"},{"Cancel","إلغاء"},{"Yes","نعم"},{"No","لا"},{"Apply","تطبيق"},
            {"Close","إغلاق"},{"Save","حفظ"},{"Discard","تجاهل"},{"Save All","حفظ الكل"},
            {"Open","فتح"},{"Retry","إعادة المحاولة"},{"Abort","إيقاف"},{"Ignore","تجاهل"},
            {"Reset","إعادة تعيين"},{"Restore Defaults","استعادة الإعدادات الافتراضية"},
            {"Help","مساعدة"},{"Yes to All","نعم للكل"},{"No to All","لا للكل"},
            {"Undo","تراجع"},{"Redo","إعادة"},{"Cut","قص"},{"Copy","نسخ"},{"Paste","لصق"},
            {"Delete","حذف"},{"Select All","تحديد الكل"},{"Show Details...","عرض التفاصيل…"},
            {"Hide Details...","إخفاء التفاصيل…"},{"Back","رجوع"},{"Next","التالي"},
            {"New Folder","مجلد جديد"},{"File name:","اسم الملف"},{"Files of type:","نوع الملفات"},
            {"Look in:","البحث في"},{"Name","الاسم"},{"Type","النوع"},{"Size","الحجم"},
            {"Date Modified","تاريخ التعديل"},{"Rename","إعادة تسمية"},{"All Files (*)","كل الملفات (*)"}
        };
        auto original=QString::fromUtf8(source);
        auto key=original.section('\t',0,0).remove('&');
        if(translations.contains(key))
            return translations.value(key)+(original.contains('\t')?original.mid(original.indexOf('\t')):QString());
        return {};
    }
};
void applyTheme() {
    static QPointer<ArabicDialogs> translator;
    if(!translator){
        translator=new ArabicDialogs(qApp);
        qApp->installTranslator(translator);
    }
    auto locale = prefs().value("region").toString();
    QLocale::setDefault(locale.isEmpty() ? QLocale::system() : QLocale(locale));
    auto font = qApp->font();
    font.setPixelSize(qRound(14 * qBound(.85, prefs().value("textScale", 1.).toDouble(), 1.35)));
    qApp->setFont(font);
    const bool d = dark();
    const auto appLocale = appLanguage(prefs(), qApp->desktopFileName());
    const bool arabic =
        danaLanguage(appLocale)
            ? appLocale == "ar"
            : prefs().value("arabic", QLocale::system().language() == QLocale::Arabic).toBool();
    qApp->setLayoutDirection(arabic ? Qt::RightToLeft : Qt::LeftToRight);
    QPalette p = qApp->style()->standardPalette();
    p.setColor(QPalette::Window, surface());
    p.setColor(QPalette::Base, d ? QColor("#252733") : Qt::white);
    p.setColor(QPalette::AlternateBase, d ? QColor("#323440") : QColor("#f1f4fa"));
    for (auto r : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText})
        p.setColor(r, d ? QColor("#edf1fa") : QColor("#172536"));
    p.setColor(QPalette::Button, d ? QColor("#3a4051") : QColor("#e7eef6"));
    p.setColor(QPalette::Highlight, accentColor());
    p.setColor(QPalette::HighlightedText, Qt::white);
    p.setColor(QPalette::PlaceholderText, d ? QColor("#a8b6cb") : QColor("#637384"));
    if (prefs().value("increaseContrast").toBool()) {
        for (auto role : {QPalette::Text, QPalette::WindowText, QPalette::ButtonText})
            p.setColor(role, d ? Qt::white : Qt::black);
        p.setColor(QPalette::Highlight, QColor("#004ca0"));
    }
    qApp->setPalette(p);
    auto selection = accents.value(prefs().value("textHighlight").toString(), p.highlight().color());
    if (prefs().value("increaseContrast").toBool())
        selection = p.highlight().color();
    qApp->setStyleSheet(
        QStringLiteral(
            "QPlainTextEdit,QTextEdit,QLineEdit{selection-background-color:@selection;selection-color:"
            "white;}"
            "QScrollBar:vertical{background:transparent;width:9px;margin:1px;}"
            "QScrollBar:horizontal{background:transparent;height:9px;margin:1px;}"
            "QScrollBar::handle{background:rgba(126,139,158,120);border-radius:3px;min-height:32px;min-"
            "width:32px;}"
            "QScrollBar::handle:hover{background:rgba(126,139,158,195);}"
            "QScrollBar::add-line,QScrollBar::sub-line{width:0;height:0;}"
            "QScrollBar::add-page,QScrollBar::sub-page{background:transparent;}"

            "QToolButton {border:0; border-radius:12px;padding:5px;} "
            "QToolButton:hover,QToolButton:checked "
            "{background:rgba(119,153,192,50);} QToolButton:pressed{background:rgba(30,126,245,80);} "
            "QLineEdit{background:rgba(130,151,174,35); border:1px solid rgba(130,155,179,36); "
            "border-radius:15px; padding:6px 11px;} QLineEdit:focus {border-color:#2188f7;} QMenu "
            "{padding:5px;border:1px solid rgba(138,146,158,60);} QMenu::item {padding:5px 18px; "
            "border-radius:5px;} QMenu::item:selected {background:#2188f7;color:white;} QPushButton "
            "{background:rgba(128,153,180,37);padding:7px 13px;border-radius:15px;} "
            "QPushButton:hover{background:rgba(72,146,237,70);} "
            "QPushButton:default{color:white;background:#1686ff;} "
            "QSplitter::handle{background:rgba(128,139,150,40);} QToolTip{padding:4px;} "
            "QAbstractItemView{border:none;outline:0;} "
            "QAbstractItemView::item:selected{background:#2188f7;color:white;border-radius:5px;}"
            "QHeaderView::section{background:rgba(120,130,152,18);border:0;padding:7px;font-weight:600;"
            "}"
            "QProgressBar{background:rgba(133,148,170,40);border:none;border-radius:5px;}"
            "QProgressBar::chunk{background:#2188f7;border-radius:5px;}"
            "QSlider::groove:horizontal{height:5px;background:rgba(132,143,168,55);border-radius:2px;}"
            "QSlider::sub-page:horizontal{background:#2188f7;border-radius:2px;}"
            "QSlider::handle:horizontal{width:18px;margin:-7px "
            "0;background:white;border-radius:9px;border:1px solid rgba(90,110,130,85);}"
            "QSpinBox{background:rgba(124,137,155,24);border-radius:8px;padding:5px 10px;}"
            "QComboBox{background:rgba(124,137,155,24);border:1px solid "
            "rgba(124,137,155,30);border-radius:9px;padding:6px 10px;}"
            "QComboBox::drop-down{border:0;width:22px;}"
            "QToolButton:focus,QPushButton:focus{border:1px solid #2188f7;}")
            .replace("@selection", selection.name())
            .replace("#2188f7", p.highlight().color().name())
            .replace("#1686ff", p.highlight().color().name()));
    if (scrollVisibility)
        scrollVisibility->reload();
    // Only the session shell publishes the three visual flags. QSaveFile
    // makes the update atomic and never exposes window or account data.
    if (qApp->desktopFileName() == "org.danaos.Shell" && QGuiApplication::platformName() == "wayland") {
        const QString runtime = qEnvironmentVariable("XDG_RUNTIME_DIR");
        if (QDir::isAbsolutePath(runtime)) {
            QSaveFile frame(runtime + "/dana-frame-mode");
            char mode = '0' + (d ? 1 : 0) + (rtl() ? 2 : 0) +
                        (prefs().value("increaseContrast").toBool() ? 4 : 0);
            if (frame.open(QIODevice::WriteOnly) && frame.putChar(mode))
                frame.commit();
        }
    }
    if (qApp->desktopFileName().startsWith("org.danaos."))
        qApp->setApplicationDisplayName(appTitle(qApp->desktopFileName(), qApp->applicationName()));
    for (auto w : QApplication::topLevelWidgets())
        w->update();
}
class ThemeWatch : public QObject {
    Q_OBJECT
  public slots:
    void reload() { applyTheme(); }
};
void installThemeWatch() {
    shareAppearance(true);
    qApp->setStyle(new DesktopStyle);
    scrollVisibility = new ScrollVisibility(qApp);
    qApp->installEventFilter(scrollVisibility);
    if (qApp->desktopFileName() == "org.danaos.Shell") {
        auto clock = new QTimer(qApp);
        auto check = [] {
            if (prefs().value("autoAppearance").toBool() && dark() != nightScheduled())
                notifySettings();
        };
        QObject::connect(clock, &QTimer::timeout, qApp, check);
        clock->start(30000);
        QTimer::singleShot(0, qApp, check);
    }
    QFont f("Inter");
    f.setStyleHint(QFont::SansSerif);
    f.setPixelSize(14);
    qApp->setFont(f);
    applyTheme();
    auto watch = new ThemeWatch;
    watch->setParent(qApp);
    QDBusConnection::sessionBus().connect({}, "/Desktop", "org.danaos.Settings", "Changed", watch,
                                          SLOT(reload()));
}
void notifySettings() {
    if (prefs().value("autoAppearance").toBool())
        prefs().setValue("dark", nightScheduled());
    shareAppearance(false);
    applyTheme();
    auto style = prefs().value("iconStyle").toString();
    static std::optional<bool> lastDark;
    if (lastDark != dark() && (style == "dark" || style == "clear"))
        exportLauncherIcons();
    lastDark = dark();
    QDBusConnection::sessionBus().send(
        QDBusMessage::createSignal("/Desktop", "org.danaos.Settings", "Changed"));
}
QToolButton *button(QString text, QString description, QWidget *parent) {
    auto b = new QToolButton(parent);
    b->setText(text);
    b->setToolTip(description);
    b->setAccessibleName(description);
    b->setFocusPolicy(Qt::StrongFocus);
    b->setCursor(Qt::PointingHandCursor);
    return b;
}
class Light : public QAbstractButton {
    const int kind;

  public:
    Light(int k) : kind(k) {
        setFixedSize(20, 26);
        setAccessibleName(QStringList{tr2("Close", "إغلاق"), tr2("Minimize", "تصغير"),
                                      tr2("Full screen", "ملء الشاشة")}
                              .at(k));
        setToolTip(accessibleName());
        setFocusPolicy(Qt::TabFocus);
    }
    void enterEvent(QEnterEvent *e) override {
        QAbstractButton::enterEvent(e);
        update();
    }
    void leaveEvent(QEvent *e) override {
        QAbstractButton::leaveEvent(e);
        update();
    }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(Qt::NoPen);
        p.setBrush(window()->isActiveWindow() || underMouse()
                       ? QColor(QStringList{"#ff6058", "#ffbd36", "#28c840"}.at(kind))
                       : QColor("#b6c1c9"));
        p.drawEllipse(QPoint(10, 13), 7, 7);
        if (underMouse() || hasFocus()) {
            p.setPen(QPen(QColor(45, 39, 33, 180), 1.35));
            if (!kind) {
                p.drawLine(7, 10, 13, 16);
                p.drawLine(7, 16, 13, 10);
            } else if (kind == 1)
                p.drawLine(6, 13, 14, 13);
            else {
                p.setPen(Qt::NoPen);
                p.setBrush(QColor(23, 62, 38, 200));
                p.drawPolygon(QPolygon{{6, 9}, {12, 9}, {6, 15}});
                p.drawPolygon(QPolygon{{14, 17}, {8, 17}, {14, 11}});
            }
        }
    }
};
Frame::Frame(QString title, int w, int h) : QWidget(nullptr, Qt::Window | Qt::FramelessWindowHint) {
    resize(w, h);
    setMinimumSize(390, 265);
    setAttribute(Qt::WA_TranslucentBackground);
    auto layout = new QVBoxLayout(this);
    layout->setContentsMargins(2, 2, 2, 2);
    layout->setSpacing(0);
    auto top = new QWidget;
    top->setFixedHeight(54);
    top->installEventFilter(this);
    top->setLayoutDirection(rtl() ? Qt::RightToLeft : Qt::LeftToRight);
    bar = new QHBoxLayout(top);
    bar->setContentsMargins(10, 4, 10, 4);
    bar->setSpacing(0);
    for (int i = 0; i < 3; i++) {
        auto light = new Light(i);
        bar->addWidget(light);
        connect(light, &QAbstractButton::clicked, this, [this, i] {
            if (!i)
                close();
            else if (i == 1)
                showMinimized();
            else if (isFullScreen())
                showNormal();
            else
                showFullScreen();
        });
    }
    bar->addSpacing(12);
    heading = new QLabel;
    heading->setTextFormat(Qt::PlainText);
    heading->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    heading->setAttribute(Qt::WA_TransparentForMouseEvents);
    heading->setStyleSheet("font-weight:600;");
    bar->addWidget(heading, 1);
    caption(title);
    layout->addWidget(top);
    body = new QVBoxLayout;
    body->setSpacing(0);
    body->setContentsMargins(0, 0, 0, 0);
    layout->addLayout(body, 1);
    command("window.close", "Window", tr2("Close", "إغلاق"), "Meta+W", [this] { close(); });
    command("window.minimize", "Window", tr2("Minimize", "تصغير"), "Meta+M",
            [this] { showMinimized(); });
    command("window.full", "Window", tr2("Full screen", "ملء الشاشة"), "Ctrl+Meta+F",
            [this] { isFullScreen() ? showNormal() : showFullScreen(); });
    command("app.quit", "App", tr2("Quit", "إنهاء"), "Meta+Q", [] { Dana::Application::quit(); });
    connect(qApp, &QGuiApplication::focusWindowChanged, this, [this](QWindow *win) {
        if (win && win == windowHandle())
            last = this;
        update();
    });
}
void Frame::caption(QString text) {
    heading->setText(heading->fontMetrics().elidedText(text, Qt::ElideMiddle, 255));
    setWindowTitle(text);
}
void Frame::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    auto c = surface();
    auto hi = dark() ? c.lighter(118) : c.lighter(104);
    if (prefs().value("tintWindows", true).toBool() && !prefs().value("increaseContrast").toBool() &&
        !prefs().value("opaque").toBool()) {
        int wall = prefs().value("wallpaper", 2).toInt();
        bool night = wall == 1 || (wall == 2 && dark());
        auto wash = night ? QColor("#59619d") : QColor("#9ed8fa");
        auto mix = [&](int a, int b) { return (a * 90 + b * 10) / 100; };
        hi = QColor(mix(hi.red(), wash.red()), mix(hi.green(), wash.green()),
                    mix(hi.blue(), wash.blue()));
    }
    QLinearGradient g(0, 0, 0, qMax(60, height() / 4));
    g.setColorAt(0, isActiveWindow() ? hi : c);
    g.setColorAt(1, c);
    p.setBrush(g);
    p.setPen(QPen(QColor(160, 176, 195, isActiveWindow() ? 116 : 65), 1));
    int radius = isFullScreen() ? 0 : 21;
    p.drawRoundedRect(QRectF(rect()).adjusted(.5, .5, -.5, -.5), radius, radius);
}
void Frame::closeEvent(QCloseEvent *e) {
    if (guard && !guard())
        e->ignore();
    else {
        removeDraft();
        e->accept();
    }
}
void Frame::mousePressEvent(QMouseEvent *e) {
    Qt::Edges edges;
    if (e->position().x() < 6)
        edges |= Qt::LeftEdge;
    if (e->position().x() > width() - 6)
        edges |= Qt::RightEdge;
    if (e->position().y() < 6)
        edges |= Qt::TopEdge;
    if (e->position().y() > height() - 6)
        edges |= Qt::BottomEdge;
    if (edges && e->button() == Qt::LeftButton)
        windowHandle()->startSystemResize(edges);
}
bool Frame::eventFilter(QObject *, QEvent *e) {
    if (e->type() == QEvent::MouseButtonDblClick) {
        isMaximized() ? showNormal() : showMaximized();
        return true;
    }
    if (e->type() == QEvent::MouseButtonPress &&
        static_cast<QMouseEvent *>(e)->button() == Qt::LeftButton && windowHandle())
        return windowHandle()->startSystemMove();
    return false;
}
QAction *Frame::command(QString id, QString group, QString text, QString key,
                        std::function<void()> action) {
    auto a = new QAction(text, this);
    a->setData(group);
    a->setObjectName(id);
    if (!key.isEmpty())
        a->setShortcut(QKeySequence(key));
    connect(a, &QAction::triggered, this, std::move(action));
    connect(a, &QAction::changed, this, [this] {
        if (isVisible() && current() == this)
            QDBusConnection::sessionBus().send(
                QDBusMessage::createSignal("/App", "org.danaos.Application", "MenuChanged"));
    });
    addAction(a);
    commands.append(a);
    return a;
}
void Frame::edit(QString text) {
    editor = new QPlainTextEdit;
    editor->setAccessibleName(tr2("Document", "المستند"));
    editor->setFrameShape(QFrame::NoFrame);
    editor->setStyleSheet("background:transparent;padding:8px;");
    editor->setPlainText(text);
    body->addWidget(editor);
    auto add = [this](QString id, QString text, QString key, auto fn) {
        return command(id, "Edit", text, key, [this, fn] { (editor->*fn)(); });
    };
    auto undo = add("edit.undo", tr2("Undo", "تراجع"), "Meta+Z", &QPlainTextEdit::undo);
    auto redo = add("edit.redo", tr2("Redo", "إعادة"), "Meta+Shift+Z", &QPlainTextEdit::redo);
    auto cut = add("edit.cut", tr2("Cut", "قص"), "Meta+X", &QPlainTextEdit::cut);
    auto copy = add("edit.copy", tr2("Copy", "نسخ"), "Meta+C", &QPlainTextEdit::copy);
    add("edit.paste", tr2("Paste", "لصق"), "Meta+V", &QPlainTextEdit::paste);
    add("edit.all", tr2("Select All", "تحديد الكل"), "Meta+A", &QPlainTextEdit::selectAll);
    for (auto a : {undo, redo, cut, copy})
        a->setEnabled(false);
    connect(editor, &QPlainTextEdit::undoAvailable, undo, &QAction::setEnabled);
    connect(editor, &QPlainTextEdit::redoAvailable, redo, &QAction::setEnabled);
    for (auto a : {cut, copy})
        connect(editor, &QPlainTextEdit::copyAvailable, a, &QAction::setEnabled);
    auto translate = [this] {
        translateText(this,editor->textCursor().selectedText().replace(QChar::ParagraphSeparator,'\n'));
    };
    command("edit.translate","Edit",tr2("Translate…","ترجمة…"),"Meta+Shift+T",translate);
    editor->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(editor,&QPlainTextEdit::customContextMenuRequested,this,[=,this](QPoint pos){
        auto menu=editor->createStandardContextMenu(pos);
        menu->setAttribute(Qt::WA_DeleteOnClose);
        menu->addSeparator();
        menu->addAction(tr2("Translate…","ترجمة…"),this,translate);
        menu->popup(editor->viewport()->mapToGlobal(pos));
    });
    guard = [this] { return discard(); };
    editor->setFocus();
}
void Frame::removeDraft() {
    if (!draft.isEmpty()) {
        QFile::remove(draft);
        draft.clear();
    }
}
void Frame::keepDraft() {
    if (!editor || !editor->document()->isModified() || editor->isReadOnly())
        return;
    auto dir = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + "/Drafts";
    if (!QDir().mkpath(dir))
        return;
    if (draft.isEmpty())
        draft = dir + "/" + QUuid::createUuid().toString(QUuid::WithoutBraces) + ".txt";
    auto data = editor->toPlainText().toUtf8();
    QSaveFile output(draft);
    if (output.open(QIODevice::WriteOnly) &&
        output.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner) &&
        output.write(data) == data.size())
        output.commit();
}
bool Frame::discard() {
    if (!editor || !editor->document()->isModified())
        return true;
    auto result = QMessageBox::question(
        this, windowTitle(), tr2("Save changes to this document?", "حفظ التعديلات على المستند؟"),
        QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel, QMessageBox::Save);
    return result == QMessageBox::Discard || (result == QMessageBox::Save && saveFile());
}
bool Frame::openFile(QString path) {
    if (path.isEmpty())
        path = QFileDialog::getOpenFileName(this);
    if (path.isEmpty() || !editor)
        return false;
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly) || f.size() > 16 * 1024 * 1024) {
        QMessageBox::warning(this, path,
                             tr2("Cannot read this file or file exceeds 16 MiB",
                                 "تعذر فتح الملف أو تجاوز حجمه 16 ميغابايت"));
        return false;
    }
    auto b = f.readAll();
    if (!QByteArrayView(b).isValidUtf8() || b.contains('\0') || f.error() != QFile::NoError) {
        QMessageBox::warning(this, path, tr2("Expected UTF-8 text", "الملف ليس نص UTF-8"));
        return false;
    }
    if (!discard())
        return false;
    removeDraft();
    file = path;
    caption(QFileInfo(path).fileName());
    editor->setPlainText(QString::fromUtf8(b));
    return true;
}
bool Frame::saveFile(bool choose) {
    auto path = (file.isEmpty() || choose) ? QFileDialog::getSaveFileName(this, {}, file) : file;
    if (path.isEmpty() || !editor)
        return false;
    auto data = editor->toPlainText().toUtf8();
    QSaveFile out(path);
    if (!out.open(QIODevice::WriteOnly) || out.write(data) != data.size() || !out.commit()) {
        QMessageBox::warning(this, path, out.errorString());
        return false;
    }
    file = path;
    removeDraft();
    caption(QFileInfo(file).fileName());
    editor->document()->setModified(false);
    return true;
}
Frame *note(QString path) {
    auto w = new Frame(tr2("Untitled", "بلا عنوان"));
    w->edit();
    w->command("notes.pin", "File", tr2("Pin as sticky note", "تثبيت كملصق"), "Meta+Shift+P", [w] {
        if (w->saveFile(false))
            QProcess::startDetached("dana-suite", {"sticky",w->file});
    });
    auto folder = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation)+"/Dana/Notes";
    w->command("notes.library","File",tr2("Folders and notes","المجلدات والملاحظات"),"Meta+Shift+O",[=]{
        if(!QDir().mkpath(folder))return;
        QDesktopServices::openUrl(QUrl::fromLocalFile(folder));
    });
    w->command("notes.organize","File",tr2("Save in folder","حفظ في مجلد"),"",[=]{
        if(!QDir().mkpath(folder))return;
        auto name=QFileDialog::getSaveFileName(w,{},folder+"/","Text (*.txt)");
        if(name.isEmpty()||QFileInfo::exists(name))return;
        auto old=w->file;w->file=name;
        if(!w->saveFile(false))w->file=old;
    });
    w->command("notes.attach","File",tr2("Attach file","إرفاق ملف"),"Meta+Shift+A",[w]{
        auto name=QFileDialog::getOpenFileName(w);
        if(name.isEmpty()||!w->saveFile(false))return;
        auto dir=w->file+".files";
        auto dst=dir+"/"+QFileInfo(name).fileName();
        if(!QDir().mkpath(dir)||!QFile::copy(name,dst)){
            QMessageBox::warning(w,w->windowTitle(),tr2("Choose a new filename.","اختر اسمًا غير موجود."));return;
        }
        w->editor->insertPlainText("\n"+QUrl::fromLocalFile(dst).toString(QUrl::FullyEncoded)+"\n");
    });
    w->command("notes.files","File",tr2("Attachments","المرفقات"),"",[w]{
        if(!w->file.isEmpty()&&QDir(w->file+".files").exists())
            QDesktopServices::openUrl(QUrl::fromLocalFile(w->file+".files"));
    });
    w->command("notes.draw","File",tr2("New drawing","رسم جديد"),"",[]{ QProcess::startDetached("dana-suite",{"annotate"}); });
    w->command("notes.rich", "File", tr2("Open in rich editor", "فتح في المحرّر المنسق"), "", [w] {
        if (w->saveFile(false))
            QProcess::startDetached("dana-suite", {"editor",w->file});
    });
    w->editor->setLineWrapMode(prefs().value("notesWrap", true).toBool() ? QPlainTextEdit::WidgetWidth
                                                                         : QPlainTextEdit::NoWrap);
    if (prefs().value("notesMono", false).toBool()) {
        auto f = QFontDatabase::systemFont(QFontDatabase::FixedFont);
        f.setPixelSize(qApp->font().pixelSize());
        w->editor->setFont(f);
    }
    w->editor->document()->setDocumentMargin(18);
    // Changing the root frame margin marks a fresh QTextDocument as edited.
    // Finish initialization before checking for unsaved work on the first open.
    w->editor->document()->setModified(false);
    w->editor->setPlaceholderText(tr2("Start writing…", "ابدأ الكتابة…"));
    w->editor->setStyleSheet("QPlainTextEdit{background:palette(base);padding:6px;border:1px solid "
                             "rgba(120,135,152,30);border-radius:14px;}");
    w->body->setContentsMargins(10, 0, 10, 10);
    w->command("file.new", "File", tr2("New", "جديد"), "Meta+N", [] { launch(Dana::Tool::Notes); });
    w->command("file.open", "File", tr2("Open…", "فتح…"), "Meta+O", [w] { w->openFile(); });
    w->command("file.save", "File", tr2("Save", "حفظ"), "Meta+S", [w] { w->saveFile(); });
    w->command("file.saveAs", "File", tr2("Save As…", "حفظ باسم…"), "Meta+Shift+S",
               [w] { w->saveFile(true); });
    for (auto id : {"file.new", "file.open", "file.save"}) {
        auto command = w->findChild<QAction *>(id);
        auto tool = button("", command->text());
        tool->setDefaultAction(command);
        tool->setIcon(QIcon::fromTheme(
            id == QString("file.new")    ? "document-new"
            : id == QString("file.open") ? "document-open"
                                         : "document-save",
            w->style()->standardIcon(id == QString("file.new")    ? QStyle::SP_FileIcon
                                     : id == QString("file.open") ? QStyle::SP_DirOpenIcon
                                                                  : QStyle::SP_DialogSaveButton)));
        tool->setIconSize({18, 18});
        w->bar->addWidget(tool);
    }
    w->bar->addSpacing(8);
    auto find = new QLineEdit;
    find->setClearButtonEnabled(true);
    find->setPlaceholderText(tr2("Find", "بحث"));
    find->setMaximumWidth(180);
    w->bar->addWidget(find);
    auto step = [=](bool backwards) {
        if (find->text().isEmpty()) {
            find->setFocus();
            return;
        }
        auto flags = backwards ? QTextDocument::FindFlags(QTextDocument::FindBackward)
                               : QTextDocument::FindFlags{};
        auto saved = w->editor->textCursor();
        if (!w->editor->find(find->text(), flags)) {
            w->editor->moveCursor(backwards ? QTextCursor::End : QTextCursor::Start);
            if (!w->editor->find(find->text(), flags)) {
                w->editor->setTextCursor(saved);
                QApplication::beep();
            }
        }
    };
    QObject::connect(find, &QLineEdit::returnPressed, w, [=] { step(false); });
    w->command("edit.find", "Edit", tr2("Find", "بحث"), "Meta+F", [=] {
        find->setFocus();
        find->selectAll();
    });
    for (bool back : {true, false}) {
        auto btn = button(back ? "↑" : "↓", back ? tr2("Previous", "السابق") : tr2("Next", "التالي"));
        w->bar->addWidget(btn);
        QObject::connect(btn, &QToolButton::clicked, w, [=] { step(back); });
        w->command(back ? "edit.prev" : "edit.next", "Edit", btn->toolTip(),
                   back ? "Meta+Shift+G" : "Meta+G", [=] { step(back); });
        w->command(back ? "edit.upper" : "edit.lower", "Edit",
                   back ? tr2("Uppercase", "أحرف كبيرة") : tr2("Lowercase", "أحرف صغيرة"), "", [=] {
                       auto c = w->editor->textCursor();
                       if (c.hasSelection())
                           c.insertText(back ? c.selectedText().toUpper() : c.selectedText().toLower());
                   });
    }
    find->setObjectName("findText");
    auto replaceBox = new QWidget;
    auto replaceRow = new QHBoxLayout(replaceBox);
    replaceRow->setContentsMargins(12, 0, 12, 2);
    auto input = new QLineEdit;
    input->setObjectName("replaceText");
    input->setPlaceholderText(tr2("Replace with", "استبدال بـ"));
    input->setClearButtonEnabled(true);
    replaceRow->addWidget(input, 1);
    auto replace = [=](bool all) {
        auto key = find->text();
        if (key.isEmpty()) {
            find->setFocus();
            return;
        }
        const auto value = input->text();
        QTextCursor c = w->editor->textCursor();
        if (all)
            c.movePosition(QTextCursor::Start);
        else if (!c.hasSelection() || c.selectedText().compare(key, Qt::CaseInsensitive) != 0) {
            step(false);
            c = w->editor->textCursor();
            if (c.selectedText().compare(key, Qt::CaseInsensitive) != 0)
                return;
        }
        c.beginEditBlock();
        if (all) {
            while (true) {
                auto next = w->editor->document()->find(key, c);
                if (next.isNull())
                    break;
                next.insertText(value);
                c.setPosition(next.position());
            }
        } else
            c.insertText(value);
        c.endEditBlock();
        w->editor->setTextCursor(c);
        if (!all)
            step(false);
    };
    for (bool all : {false, true}) {
        auto b = new QPushButton(all ? tr2("Replace all", "استبدال الكل") : tr2("Replace", "استبدال"));
        replaceRow->addWidget(b);
        QObject::connect(b, &QPushButton::clicked, w, [=] { replace(all); });
        if (all)
            w->command("edit.replaceAll", "Edit", b->text(), "", [=] {
                if (replaceBox->isHidden()) {
                    replaceBox->show();
                    input->setFocus();
                    return;
                }
                replace(true);
            });
    }
    auto closeReplace = button("×", tr2("Close replace", "إغلاق الاستبدال"));
    replaceRow->addWidget(closeReplace);
    QObject::connect(closeReplace, &QToolButton::clicked, replaceBox, &QWidget::hide);
    w->body->insertWidget(0, replaceBox);
    replaceBox->hide();
    auto showReplace = [=] {
        replaceBox->show();
        if (find->text().isEmpty())
            find->setFocus();
        else
            input->setFocus();
    };
    w->command("edit.replace", "Edit", tr2("Find and replace…", "بحث واستبدال…"), "Meta+Alt+F",
               showReplace);
    auto reveal = button("↔", tr2("Find and replace…", "بحث واستبدال…"));
    w->bar->addWidget(reveal);
    QObject::connect(reveal, &QToolButton::clicked, w, showReplace);
    QObject::connect(input, &QLineEdit::returnPressed, w, [=] { replace(false); });
    auto stats = new QLabel;
    stats->setObjectName("counts");
    stats->setContentsMargins(12, 6, 12, 0);
    stats->setHidden(!prefs().value("notesCounts", true).toBool());
    stats->setStyleSheet("color:palette(placeholder-text);font-size:12px;");
    w->body->addWidget(stats);
    auto count = [=] {
        auto c = w->editor->textCursor();
        stats->setText(tr2("%1 characters   ·   %2 selected", "%1 حرف   ·   %2 محدد")
                           .arg(w->editor->document()->characterCount() - 1)
                           .arg(c.selectionEnd() - c.selectionStart()));
    };
    QObject::connect(w->editor, &QPlainTextEdit::selectionChanged, w, count);
    QObject::connect(w->editor, &QPlainTextEdit::textChanged, w, count);
    count();
    auto timer = new QTimer(w);
    timer->setSingleShot(true);
    QObject::connect(w->editor, &QPlainTextEdit::textChanged, w, [timer] { timer->start(1250); });
    QObject::connect(timer, &QTimer::timeout, w, [w] { w->keepDraft(); });
    w->command("file.drafts", "File", tr2("Recover Draft…", "استعادة مسودة…"), "", [w] {
        auto dir = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + "/Drafts";
        auto path =
            QFileDialog::getOpenFileName(w, tr2("Recover Draft", "استعادة مسودة"), dir, "*.txt");
        if (path.isEmpty())
            return;
        auto draft = note(path);
        if (draft->file.isEmpty()) {
            delete draft;
            return;
        }
        draft->file.clear();
        draft->caption(tr2("Recovered note", "ملاحظة مستعادة"));
        draft->editor->document()->setModified(true);
        draft->setAttribute(Qt::WA_DeleteOnClose);
        draft->show();
    });
    if (!path.isEmpty())
        w->openFile(path);
    return w;
}
void launch(Dana::Tool kind, QString arg) {
    auto w = kind == Dana::Tool::Notes    ? note(arg)
             : kind == Dana::Tool::Delver ? files(arg)
                                          : utility(kind, arg);
    w->setAttribute(Qt::WA_DeleteOnClose);
    last = w;
    w->show();
    w->raise();
    w->activateWindow();
}
class AppBus : public QObject, protected QDBusContext {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.danaos.Application")
    Dana::Tool kind;
    bool trusted() {
        if (!calledFromDBus())
            return true;
        auto bus = connection().interface();
        if (!bus || bus->serviceOwner("org.danaos.Shell").value() != message().service())
            return false;
        auto pid = bus->servicePid(message().service()).value();
        auto exe = QFileInfo(QString("/proc/%1/exe").arg(pid)).canonicalFilePath();
        return !exe.isEmpty() &&
               exe == QFileInfo(QCoreApplication::applicationDirPath() + "/dana-shell")
                          .canonicalFilePath();
    }

  public:
    AppBus(Dana::Tool k) : kind(k) {}
  public slots:
    void Open(QString arg) {
        if (calledFromDBus() && !trusted()) {
            auto pid = connection().interface()->servicePid(message().service()).value();
            if (QFileInfo(QString("/proc/%1/exe").arg(pid)).canonicalFilePath() !=
                QCoreApplication::applicationFilePath())
                return;
        }
        if (arg.isEmpty() && last && last->isVisible()) {
            if (last->isMinimized())
                last->showNormal();
            last->raise();
            last->activateWindow();
            return;
        }
        launch(kind, arg);
    }
    QString Menu() {
        if (!trusted() || !last)
            return {};
        QJsonArray a;
        for (auto x : last->commands)
            a.append(QJsonObject{{"id", x->objectName()},
                                 {"label", x->text()},
                                 {"group", x->data().toString()},
                                 {"key", x->shortcut().toString()},
                                 {"enabled", x->isEnabled()}});
        return QString::fromUtf8(
            QJsonDocument(QJsonObject{{"window", QString::number(last->winId())}, {"actions", a}})
                .toJson(QJsonDocument::Compact));
    }
    void Invoke(QString target, QString id) {
        if (!trusted() || !last || !last->isVisible() || target != QString::number(last->winId()) ||
            QApplication::activeModalWidget())
            return;
        for (auto a : last->commands)
            if (a->objectName() == id && a->isEnabled()) {
                a->trigger();
                return;
            }
    }
};
} // namespace DK
namespace Dana {
using namespace DK;
struct Application::Impl {
    QApplication instance;
    Impl(int &argc, char **argv) : instance(argc, argv) {}
};
Application::Application(int &argc, char **argv, String id, String name) : impl(new Impl(argc, argv)) {
    qApp->setDesktopFileName(qs(id));
    qApp->setApplicationName(qs(name));
    qApp->setOrganizationName("DanaOS");
    installThemeWatch();
}
Application::~Application() = default;
int Application::run() {
    return qApp->exec();
}
int Application::launch(Tool kind) {
    auto bus = QDBusConnection::sessionBus();
    const auto id = qApp->desktopFileName();
    auto paths = qApp->arguments().mid(1);
    if (paths.isEmpty())
        paths.append(QString{});
    for (auto &arg : paths)
        if (arg.startsWith("file:"))
            arg = QUrl(arg).toLocalFile();
    if (bus.isConnected() && !bus.registerService(id)) {
        QDBusInterface remote(id, "/App", "org.danaos.Application", bus);
        for (const auto &arg : paths)
            remote.call("Open", arg);
        return 0;
    }
    DK::AppBus bridge(kind);
    if (bus.isConnected()) {
        bus.registerObject("/App", &bridge, QDBusConnection::ExportAllSlots);
        qApp->setQuitOnLastWindowClosed(kind != Tool::Notes && kind != Tool::Delver);
    }
    for (const auto &arg : paths)
        DK::launch(kind, arg);
    return run();
}
void Application::quit() {
    QList<Frame *> windows;
    for (auto w : QApplication::topLevelWidgets())
        if (auto f = dynamic_cast<Frame *>(w); f && f->isVisible())
            windows << f;
    for (auto w : windows)
        if (w->guard && !w->guard())
            return;
    for (auto w : windows)
        w->removeDraft();
    qApp->quit();
}
struct Window::Impl {
    Frame widget;
    Impl(QString title, int w, int h) : widget(title, w, h) {}
};
Window::Window(String title, int w, int h) : impl(new Impl(qs(title), w, h)) {}
Window::~Window() = default;
void Window::show() {
    impl->widget.show();
}
void Window::title(String t) {
    impl->widget.caption(qs(t));
}
void Window::action(Action a) {
    impl->widget.command(qs(a.id), qs(a.menu), qs(a.label), qs(a.shortcut), std::move(a.invoke));
}
void Window::enable(const String &id, bool e) {
    for (auto a : impl->widget.commands)
        if (a->objectName() == qs(id))
            a->setEnabled(e);
}
void Window::addButton(String t, std::function<void()> fn) {
    auto b = new QPushButton(qs(t));
    impl->widget.bar->addWidget(b);
    QObject::connect(b, &QPushButton::clicked, b, std::move(fn));
}
void Window::addEditor(String t) {
    impl->widget.edit(qs(t));
}
void Window::addTextField(String h, std::function<void(String)> fn, bool secure) {
    auto e = new QLineEdit;
    e->setPlaceholderText(qs(h));
    if (secure)
        e->setEchoMode(QLineEdit::Password);
    impl->widget.body->addWidget(e);
    QObject::connect(e, &QLineEdit::textChanged, e, [fn](QString s) { fn(s.toStdString()); });
}
void Window::addSwitch(String t, bool b, std::function<void(bool)> fn) {
    auto a = new QCheckBox(qs(t));
    a->setChecked(b);
    impl->widget.body->addWidget(a);
    QObject::connect(a, &QCheckBox::toggled, a, std::move(fn));
}
void Window::addSlider(int v, std::function<void(int)> fn) {
    auto s = new QSlider(Qt::Horizontal);
    s->setRange(0, 100);
    s->setValue(v);
    impl->widget.body->addWidget(s);
    QObject::connect(s, &QSlider::valueChanged, s, std::move(fn));
}
String Window::text() const {
    return impl->widget.editor ? impl->widget.editor->toPlainText().toStdString() : "";
}
void Window::setText(String t) {
    if (impl->widget.editor)
        impl->widget.editor->setPlainText(qs(t));
}
bool Window::open() {
    return impl->widget.openFile();
}
bool Window::save() {
    return impl->widget.saveFile();
}
void Window::confirmClose(std::function<bool()> f) {
    impl->widget.guard = std::move(f);
}
void Window::message(String t, String s) {
    QMessageBox::information(&impl->widget, qs(t), qs(s));
}
} // namespace Dana
#include "native.moc"
