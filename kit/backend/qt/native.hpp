#pragma once
#include <DanaKit/DanaKit.hpp>
#include <QtWidgets>
#include <QtDBus>
#include <QtConcurrent>
namespace DK {
inline QString qs(const std::string &s) {
    return QString::fromStdString(s);
}
inline bool rtl() {
    return QApplication::layoutDirection() == Qt::RightToLeft;
}
inline QString tr2(const char *en, const char *ar) {
    const auto key = QString::fromUtf8(en);
    if (!rtl())
        return key;
    static const QJsonObject arabic = [] {
        QFile catalog(QStringLiteral(":/danaos/ar.json"));
        if (!catalog.open(QIODevice::ReadOnly))
            return QJsonObject{};
        return QJsonDocument::fromJson(catalog.readAll()).object();
    }();
    const auto translated = arabic.value(key).toString();
    return translated.isEmpty() || translated == key ? QString::fromUtf8(ar) : translated;
}
inline QSettings prefs() {
    return QSettings(QSettings::IniFormat, QSettings::UserScope, "DanaOS", "Desktop");
}
inline bool dark() {
    return prefs().value("dark", false).toBool();
}
QColor surface();
void applyTheme();
void notifySettings();
QIcon glyph(QString name, int size = 96);
void landscape(QPainter &p, QRect rect, bool night);
QToolButton *button(QString text, QString description, QWidget *parent = nullptr);
class Frame : public QWidget {
  public:
    QHBoxLayout *bar;
    QVBoxLayout *body;
    QLabel *heading;
    QList<QAction *> commands;
    QPlainTextEdit *editor = nullptr;
    QString file;
    QString draft;
    void keepDraft();
    void removeDraft();
    std::function<bool()> guard;
    explicit Frame(QString caption, int w = 680, int h = 520);
    void caption(QString text);
    QAction *command(QString id, QString group, QString text, QString key,
                     std::function<void()> action);
    void edit(QString text = {});
    bool openFile(QString path = {});
    bool saveFile(bool choose = false);
    bool discard();

  protected:
    void paintEvent(QPaintEvent *) override;
    void closeEvent(QCloseEvent *) override;
    bool eventFilter(QObject *, QEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
};
Frame *files(QString path);
Frame *disks();
Frame *utility(Dana::Tool kind, QString arg);
Frame *note(QString path);
Frame *current();
void launch(Dana::Tool kind, QString arg = {});

void installThemeWatch();
} // namespace DK
