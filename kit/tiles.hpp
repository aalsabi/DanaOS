#pragma once
#include "appnames.hpp"
#include <QGuiApplication>
#include <QPainterPath>
#include <QPainter>
#include <QIcon>
#include <QSettings>
#include <QStandardPaths>
#include <QDir>
#include <QFileInfo>
#include <QMap>
#include <QRegularExpression>
namespace DK {
inline const QMap<QString, QColor> accents{
    {"blue", "#1377eb"},   {"violet", "#8651d6"}, {"rose", "#d83773"}, {"red", "#d94338"},
    {"orange", "#c36404"}, {"green", "#168653"},  {"teal", "#047e96"}, {"graphite", "#626b7b"}};
inline QString resolveStyle(QString style, const QSettings &cfg) {
    const auto variant = cfg.value("iconVariant", "auto").toString();
    if (style == "clear" &&
        (variant == "dark" || (variant == "auto" && cfg.value("dark", false).toBool())))
        return "clear-dark";
    if (style == "dark" && cfg.value("autoDarkIcons").toBool() && !cfg.value("dark", false).toBool())
        return "default";
    return style;
}
// Keep the launcher (original DanaKit ABI) and Qt desktop on the same icon
// renderer. All transformations apply to a copy of the app-provided artwork.
struct TileTheme {
    QColor accent;
    QString style;
    int tint;
    bool enabled;
    TileTheme() {
        QSettings cfg(QSettings::IniFormat, QSettings::UserScope, "DanaOS", "Desktop");
        enabled = cfg.value("externalIcons", true).toBool();
        style = resolveStyle(cfg.value("iconStyle", "default").toString(), cfg);
        tint = qBound(0, cfg.value("glassTint", 48).toInt(), 100);
        accent = accents.value(cfg.value("accent").toString(), accents["blue"]);
    }
    // The theme cache can still contain a miss after a new Flatpak is installed.
    // Read only exported app icons, keeping the original case of the desktop ID.
    static QIcon exportedIcon(const QString &id) {
        static const QRegularExpression name(R"(^[A-Za-z0-9_-]+(?:\.[A-Za-z0-9_-]+){2,}$)");
        if (id.size() > 255 || !name.match(id).hasMatch())
            return {};
        const auto user = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
        for (const auto &root : {user + "/flatpak", QString("/var/lib/flatpak")}) {
            const QDir icons(root + "/exports/share/icons/hicolor");
            if (!icons.exists())
                continue;
            for (const auto &size : {"192x192", "256x256", "128x128", "scalable", "512x512",
                                     "96x96", "64x64", "48x48", "32x32"}) {
                const QString folder(size);
                auto file = icons.filePath(folder + "/apps/" + id +
                                           (folder == "scalable" ? ".svg" : ".png"));
                if (QFileInfo(file).isFile())
                    return QIcon(file);
            }
        }
        return {};
    }
    QPixmap render(QString id, QIcon original) const {
        if (id.endsWith(".desktop"))
            id.chop(8);
        if (original.isNull()) {
            const auto app = DanaNames::identity(id.toLower().toStdString());
            original = exportedIcon(app ? QString::fromLatin1(app->desktop.data(), app->desktop.size()) : id);
        }
        if (!enabled)
            return original.pixmap(192);
        id = id.toLower();
        bool calc = id == "org.kde.kcalc" || id == "org.gnome.calculator" || id == "kcalc";
        bool edit = id == "org.kde.kwrite" || id == "org.gnome.texteditor" || id == "kwrite";
        const bool clock = id == "org.gnome.clocks";
        const bool electron = id == "electron" && original.isNull();
        if (!calc && !edit && !clock && !electron && original.isNull())
            return {};
        bool clear = style.startsWith("clear"), tinted = style == "tinted",
             night = style.endsWith("dark");
        const bool mono = clear || tinted;
        QPixmap icon(192, 192);
        icon.fill(Qt::transparent);
        QPainter p(&icon);
        p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
        p.scale(3, 3);
        QPainterPath tile;
        tile.moveTo(32, 1.5);
        tile.cubicTo(57, 1.5, 62.5, 5, 62.5, 32);
        tile.cubicTo(62.5, 59, 57, 62.5, 32, 62.5);
        tile.cubicTo(7, 62.5, 1.5, 59, 1.5, 32);
        tile.cubicTo(1.5, 5, 7, 1.5, 32, 1.5);
        tile.closeSubpath();
        QColor top = night ? QColor("#4a5163") : QColor("#ffffff");
        QColor bottom = night ? QColor("#10121b") : QColor("#dce3ec");
        if (clear) {
            top.setAlpha(122 + tint);
            bottom.setAlpha(115 + tint);
        }
        if (tinted) {
            top = accent.darker(154);
            bottom = accent.darker(415);
        }
        if ((calc || clock) && !mono) {
            top = QColor("#65697a");
            bottom = QColor("#161925");
        }
        if (electron && !mono) {
            top = QColor("#265578");
            bottom = QColor("#11182f");
        }
        QLinearGradient base(0, 1, 0, 63);
        base.setColorAt(0, top);
        base.setColorAt(1, bottom);
        p.fillPath(tile, base);
        p.setClipPath(tile);
        auto tone = [&](QColor color) {
            if (!mono)
                return color;
            const int value = color.lightness();
            return QColor::fromHsl(
                tinted ? accent.hslHue() : 215, tinted ? 165 : 35,
                clear && !night ? 40 + (value * 145 / 255) : 88 + (value * 151 / 255), color.alpha());
        };
        auto slab = [&](QRectF r, double radius, QColor color) {
            p.setPen(Qt::NoPen);
            p.setBrush(tone(color));
            p.drawRoundedRect(r, radius, radius);
        };
        if (calc) {
            slab({9, 9, 46, 10}, 4, "#101522");
            for (int i = 0; i < 3; ++i)
                slab({45. - 7 * i, 11, 5, 6}, 1.5, "#ddecf6");
            for (int x = 0; x < 4; x++)
                for (int y = 0; y < 3; y++)
                    slab({9. + 12 * x, 23. + 12 * y, 10, 10}, 5,
                         x == 3   ? "#ff9b0b"
                         : y == 0 ? "#b0b5c1"
                                  : "#f7f8fc");
            p.setPen(QPen(Qt::white, 1.35, Qt::SolidLine, Qt::RoundCap));
            for (int y : {28, 40, 50, 54})
                p.drawLine(47, y, 53, y);
            p.drawLine(50, 25, 50, 31);
        } else if (electron) {
            p.save();
            p.translate(32, 32);
            p.setBrush(Qt::NoBrush);
            p.setPen(QPen(tone("#8bdafb"), 2.1, Qt::SolidLine, Qt::RoundCap));
            for (int angle = 0; angle < 3; ++angle) {
                p.drawArc(QRectF(-24, -9, 48, 18), 24 * 16, 324 * 16);
                p.drawPoint(QPointF(24, 0));
                p.rotate(120);
            }
            p.setBrush(tone("#ffffff"));
            p.setPen(Qt::NoPen);
            p.drawEllipse(QPointF(), 4, 4);
            p.restore();
        } else if (clock) {
            p.save();
            p.translate(32, 32);
            p.setPen(Qt::NoPen);
            p.setBrush(tone(night ? QColor("#272d39") : QColor("#fcfdff")));
            p.drawEllipse(QPointF(), 26, 26);
            auto ink = tone(night ? QColor("#fafbff") : QColor("#191c27"));
            for (int i = 0; i < 12; ++i) {
                p.setPen(QPen(ink, i % 3 == 0 ? 2.4 : 1.4, Qt::SolidLine, Qt::RoundCap));
                p.drawLine(0, -22, 0, i % 3 == 0 ? -19 : -21);
                p.rotate(30);
            }
            p.setPen(QPen(ink, 3.4, Qt::SolidLine, Qt::RoundCap));
            p.drawLine(0, 0, -11, -8);
            p.drawLine(0, 0, 15, -9);
            p.setPen(QPen(tone("#ff7319"), 1.5, Qt::SolidLine, Qt::RoundCap));
            p.drawLine(0, -5, 0, 21);
            p.setBrush(tone("#ff7319"));
            p.drawEllipse(QPointF(), 1.8, 1.8);
            p.restore();
        } else if (edit) {
            slab({12, 7, 39, 51}, 5, "#9ebad8");
            slab({12, 6, 39, 50}, 5, "#ffffff");
            for (int i = 0; i < 6; i++)
                slab({16., 14. + 7 * i, 30, 1.25}, .6, "#96b5d7");
            p.save();
            p.translate(41, 35);
            p.rotate(34);
            slab({-4, -27, 8, 44}, 2, "#1972ed");
            slab({-2, -24, 1.5, 38}, .7, "#8adaff");
            slab({-4, -22, 8, 3}, .5, "#ced7e6");
            p.setBrush(tone("#192c51"));
            p.drawPolygon(QPolygon{{-4, 17}, {4, 17}, {0, 25}});
            p.restore();
        } else {
            auto img = original.pixmap(156, 156).toImage().convertToFormat(QImage::Format_ARGB32);
            if (img.isNull())
                return {};
            if (mono) {
                for (int y = 0; y < img.height(); ++y) {
                    auto row = reinterpret_cast<QRgb *>(img.scanLine(y));
                    for (int x = 0; x < img.width(); ++x) {
                        const auto pixel = row[x];
                        const int v = qGray(pixel);
                        row[x] = tone(QColor(v, v, v, qAlpha(pixel))).rgba();
                    }
                }
            }
            QSizeF shape(img.size());
            shape.scale(51, 51, Qt::KeepAspectRatio);
            QRectF target(QPointF(), shape);
            target.moveCenter({32, 32});
            p.drawImage(target, img);
        }
        QRadialGradient glow(20, 2, 46);
        glow.setColorAt(0, QColor(255, 255, 255, 60));
        glow.setColorAt(1, Qt::transparent);
        p.fillPath(tile, glow);
        p.setClipping(false);
        QLinearGradient rim(0, 1, 0, 63);
        rim.setColorAt(0, QColor(255, 255, 255, 222));
        rim.setColorAt(1, QColor(31, 44, 74, 88));
        p.strokePath(tile, QPen(rim, 1.1));
        p.end();
        return icon;
    }
};
} // namespace DK
