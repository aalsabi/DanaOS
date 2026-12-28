#include "native.hpp"
#include "appearance.hpp"
namespace DK {
void landscape(QPainter &p, QRect rect, bool night) {
    static const QImage lightWallpaper(":/danaos/light.jpg");
    static const QImage darkWallpaper(":/danaos/dark.jpg");
    const auto &image = night ? darkWallpaper : lightWallpaper;
    if (!image.isNull() && !rect.isEmpty()) {
        QSizeF crop = rect.size();
        crop.scale(QSizeF(image.size()), Qt::KeepAspectRatio);
        QRectF source(QPointF(), crop);
        source.moveCenter(QPointF(image.width() / 2., image.height() / 2.));
        p.save();
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        p.drawImage(QRectF(rect), image, source);
        p.restore();
        return;
    }
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.translate(rect.topLeft());
    p.scale(rect.width() / 960., rect.height() / 540.);
    QLinearGradient sky(0, 0, 0, 367);
    sky.setColorAt(0, "#9fdcff");
    sky.setColorAt(.5, "#e1dacc");
    sky.setColorAt(1, "#ffe1af");
    p.fillRect(QRect(0, 0, 960, 540), sky);
    QRadialGradient glow(620, 160, 235);
    glow.setColorAt(0, QColor(255, 248, 240, 190));
    glow.setColorAt(1, Qt::transparent);
    p.fillRect(QRect(350, 0, 520, 397), glow);
    p.setPen(Qt::NoPen);
    QRadialGradient sun(601, 133, 106);
    sun.setColorAt(0, "#fffcf7");
    sun.setColorAt(1, "#ffe4c8");
    p.setBrush(sun);
    p.drawEllipse(QPointF(621, 162), 65, 65);
    auto dune = [&](QPainterPath path, int y, int depth, const char *a, const char *b) {
        path.lineTo(960, 541);
        path.lineTo(0, 541);
        path.closeSubpath();
        QLinearGradient g(0, y, 0, y + depth);
        g.setColorAt(0, a);
        g.setColorAt(1, b);
        p.fillPath(path, g);
    };
    QPainterPath r({0, 270});
    r.cubicTo(244, 355, 427, 244, 586, 301);
    r.cubicTo(748, 367, 787, 221, 960, 230);
    dune(r, 236, 163, "#ffcd9f", "#db7761");
    QPainterPath a({0, 301});
    a.cubicTo(122, 337, 208, 326, 346, 288);
    a.cubicTo(475, 251, 525, 349, 671, 329);
    a.cubicTo(814, 312, 861, 224, 960, 274);
    dune(a, 263, 148, "#ffc39d", "#c35e61");
    QPainterPath b({0, 330});
    b.cubicTo(133, 383, 218, 363, 380, 315);
    b.cubicTo(500, 278, 553, 359, 701, 352);
    b.cubicTo(800, 348, 866, 283, 960, 305);
    dune(b, 299, 140, "#ffac88", "#a74964");
    QPainterPath c({0, 368});
    c.cubicTo(129, 345, 214, 483, 349, 378);
    c.cubicTo(435, 310, 521, 385, 650, 348);
    c.cubicTo(775, 305, 867, 354, 960, 357);
    dune(c, 334, 150, "#d77e85", "#713675");
    QPainterPath d({0, 397});
    d.cubicTo(98, 277, 185, 457, 323, 390);
    d.cubicTo(432, 338, 552, 448, 691, 407);
    d.cubicTo(783, 374, 839, 389, 960, 365);
    dune(d, 355, 139, "#bc738b", "#523578");
    QPainterPath e({0, 471});
    e.cubicTo(126, 463, 198, 348, 306, 386);
    e.cubicTo(444, 434, 523, 464, 673, 407);
    e.cubicTo(804, 357, 835, 408, 960, 408);
    dune(e, 375, 155, "#a37095", "#3f3477");
    QPainterPath f({0, 466});
    f.cubicTo(109, 441, 129, 403, 272, 451);
    f.cubicTo(388, 494, 508, 371, 611, 417);
    f.cubicTo(790, 488, 862, 406, 960, 434);
    dune(f, 408, 152, "#72629b", "#212760");
    QPainterPath g({0, 457});
    g.cubicTo(146, 522, 186, 496, 303, 460);
    g.cubicTo(427, 426, 542, 542, 721, 477);
    g.cubicTo(769, 458, 886, 434, 960, 466);
    dune(g, 451, 104, "#58619d", "#19245b");
    QPainterPath h({0, 512});
    h.cubicTo(213, 453, 247, 551, 385, 502);
    h.cubicTo(534, 451, 640, 551, 775, 493);
    h.cubicTo(869, 454, 918, 505, 960, 507);
    dune(h, 485, 65, "#384886", "#192557");
    if (night)
        p.fillRect(QRect(0, 0, 960, 540), QColor(5, 15, 53, 145));
    p.restore();
}
// Continuous corners and layered vector artwork drawn at the requested resolution.
QIcon styledGlyph(const QString &name, int size, const QString &style, QColor accent, int tint) {
    QPixmap pm(size, size);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.scale(size / 64., size / 64.);
    p.setPen(Qt::NoPen);
    const bool darkTile = style == "dark", smoked = style == "clear-dark",
               glass = style == "clear" || smoked, colored = style == "tinted";
    const bool mono = glass || colored;
    auto grad = [](QColor a, QColor b, int top = 2, int bottom = 62) {
        QLinearGradient g(0, top, 0, bottom);
        g.setColorAt(0, a);
        g.setColorAt(1, b);
        return g;
    };
    auto pen = [&](QColor c, qreal weight) {
        p.setPen(QPen(c, weight, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);
    };
    auto rect = [&](double x, double y, double w, double h, double r, QBrush c) {
        p.setPen(Qt::NoPen);
        p.setBrush(c);
        p.drawRoundedRect(QRectF(x, y, w, h), r, r);
    };
    auto disc = [&](double x, double y, double r, QBrush c) {
        p.setPen(Qt::NoPen);
        p.setBrush(c);
        p.drawEllipse(QPointF(x, y), r, r);
    };
    auto pick = [&](QColor c) {
        if (!mono)
            return c;
        int light = c.lightness();
        QColor base = colored ? accent : QColor("#8093a6");
        base.setHsl(base.hslHue(), colored ? 175 : 32, qBound(26, light * 3 / 4 + 45, 235), c.alpha());
        return base;
    };
    QColor white = colored ? accent.lighter(176) : QColor("#ffffff");
    QColor ink = pick("#243354");
    bool folder = name == "folder" || name.startsWith("folder.");
    if (name == "file") {
        rect(11, 3, 42, 58, 6, QColor("#c2cbd7"));
        rect(12, 4, 40, 56, 5, grad(Qt::white, QColor("#eef1f9")));
        for (int y : {21, 28, 35, 42})
            rect(19, y, y == 42 ? 16 : 26, 2, 1, QColor("#afbac9"));
        return QIcon(pm);
    }
    QPainterPath tile;
    tile.moveTo(32, 1.5);
    tile.cubicTo(57, 1.5, 62.5, 5, 62.5, 32);
    tile.cubicTo(62.5, 59, 57, 62.5, 32, 62.5);
    tile.cubicTo(7, 62.5, 1.5, 59, 1.5, 32);
    tile.cubicTo(1.5, 5, 7, 1.5, 32, 1.5);
    tile.closeSubpath();
    static const QMap<QString, QColor> colors{
        {"Delver", "#136fef"},   {"Apps", "#5137bc"},    {"Notes", "#ecaa22"},
        {"Settings", "#8795ac"}, {"Capture", "#22243b"}, {"Software", "#015ded"},
        {"Preview", "#018ab1"},  {"Disks", "#52637e"},   {"Trash", "#b8c1ce"}};
    auto hue = colors.value(name, accent);
    if (!folder) {
        QColor top = hue.lighter(155), bottom = hue.darker(112);
        if (name.startsWith("Terminal")) {
            top = QColor("#66758c");
            bottom = QColor("#191f2c");
        }
        if (name == "Settings" || name == "Trash" || name == "Disks")
            top = QColor("#f0f6ff");
        if (name == "Apps")
            top = QColor("#328fff");
        if (name == "Preview")
            top = QColor("#4ae0d5");
        if (name == "Notes")
            top = QColor("#ffdf46");
        if (name == "Software")
            top = QColor("#18ceff");
        if (name == "Delver")
            top = QColor("#19caff");
        if (darkTile || colored) {
            top = colored ? accent.darker(200) : QColor("#464d60");
            bottom = QColor("#101321");
        }
        if (glass) {
            top = smoked ? QColor(73, 87, 110, 125 + tint) : QColor(246, 251, 255, 112 + tint);
            bottom = smoked ? QColor(11, 18, 33, 138 + tint) : QColor(143, 165, 192, 90 + tint);
        }
        p.fillPath(tile, grad(top, bottom));
        QRadialGradient shine(18, 5, 53);
        shine.setColorAt(0, QColor(255, 255, 255, smoked ? 50 : glass ? 98 : 52));
        shine.setColorAt(1, Qt::transparent);
        p.fillPath(tile, shine);
        p.setClipPath(tile);
    }
    if (folder) {
        QColor tone = accent;
        QPainterPath back;
        back.moveTo(3, 46);
        back.lineTo(3, 16);
        back.quadTo(3, 10, 9, 10);
        back.lineTo(22, 10);
        back.cubicTo(28, 10, 27, 16, 34, 16);
        back.lineTo(55, 16);
        back.quadTo(61, 16, 61, 23);
        back.lineTo(61, 46);
        back.closeSubpath();
        p.fillPath(back, tone.darker(110));
        rect(7, 19, 50, 26, 4, QColor(255, 255, 255, 205));
        rect(6, 21, 52, 26, 4, white);
        rect(2, 23, 60, 33, 6, grad(tone.lighter(172), tone.lighter(112), 23, 55));
        rect(4, 24, 56, 1.5, .75, QColor(255, 255, 255, 155));
        auto badge = name.section('.', 1);
        pen(tone.darker(143), 2.3);
        if (badge == "desktop") {
            p.drawRoundedRect(QRectF(21, 31, 22, 14), 2, 2);
            p.drawLine(32, 45, 32, 49);
            p.drawLine(27, 49, 37, 49);
        } else if (badge == "documents" || badge == "templates") {
            p.drawRoundedRect(QRectF(24, 30, 16, 20), 2, 2);
            if (badge == "templates")
                p.drawLine(25, 35, 39, 35);
            else
                for (int y : {35, 40, 45})
                    p.drawLine(28, y, y == 45 ? 33 : 36, y);
        } else if (badge == "downloads") {
            p.drawLine(32, 30, 32, 44);
            p.drawPolyline(QPolygon{{25, 37}, {32, 44}, {39, 37}});
            p.drawLine(23, 49, 41, 49);
        } else if (badge == "music") {
            p.drawPolyline(QPolygon{{28, 46}, {28, 33}, {40, 30}, {40, 43}});
            p.drawLine(28, 37, 40, 34);
            for (auto c : {QPoint(25, 46), QPoint(37, 43)})
                disc(c.x(), c.y(), 3.8, tone.darker(143));
        } else if (badge == "pictures") {
            p.drawRoundedRect(QRectF(21, 31, 22, 17), 3, 3);
            p.drawPolyline(QPolygon{{22, 44}, {28, 38}, {34, 44}, {38, 40}, {42, 44}});
            disc(36, 36, 2, tone.darker(143));
        } else if (badge == "videos") {
            p.drawRoundedRect(QRectF(19, 33, 17, 14), 3, 3);
            p.drawPolygon(QPolygon{{36, 38}, {44, 33}, {44, 47}, {36, 42}});
        } else if (badge == "public") {
            p.drawEllipse(QPoint(32, 40), 10, 10);
            p.drawEllipse(QPoint(32, 40), 4, 10);
            p.drawLine(22, 40, 42, 40);
        } else if (badge == "home") {
            p.drawPolyline(QPolygon{{20, 40}, {32, 30}, {44, 40}});
            p.drawPolyline(QPolygon{{24, 38}, {24, 49}, {40, 49}, {40, 38}});
        }
        p.end();
        return QIcon(pm);
    } else if (name == "Delver") {
        QPainterPath face;
        face.moveTo(40, -1);
        face.cubicTo(34, 9, 29, 23, 28, 35);
        face.quadTo(28, 37, 30, 37);
        face.lineTo(36, 37);
        face.cubicTo(35, 48, 37, 58, 40, 65);
        face.lineTo(65, 65);
        face.lineTo(65, -1);
        face.closeSubpath();
        p.fillPath(face, grad(white, pick("#d6ecff")));
        p.strokePath(face, QPen(QColor(33, 68, 125, 70), 1));
        for (int x : {18, 46})
            rect(x - 1.6, 18, 3.2, 9, 1.6, ink);
        QPainterPath smile;
        smile.moveTo(13, 40);
        smile.cubicTo(22, 50, 42, 50, 51, 40);
        pen(ink, 2.65);
        p.drawPath(smile);
    } else if (name.startsWith("Terminal")) {
        rect(7, 9, 50, 46, 10, grad(pick("#b9c1d5"), pick("#747d90"), 9, 55));
        rect(8, 10, 48, 44, 9, grad(pick("#303446"), pick("#060814"), 10, 54));
        pen(white, 3.1);
        p.drawPolyline(QPolygon{{17, 22}, {25, 29}, {17, 36}});
        p.drawLine(30, 36, 41, 36);
        if (name == "TerminalServer") {
            for (int y : {41, 47}) {
                rect(37, y, 14, 4, 1.4, pick("#3cdcca"));
                disc(40, y + 2, 1, ink);
            }
        } else if (name == "TerminalClient") {
            pen(pick("#66bcff"), 2.7);
            p.drawPolyline(QPolygon{{40, 42}, {49, 42}, {49, 51}});
            p.drawLine(40, 51, 49, 42);
        }
    } else if (name == "Apps") {
        static const char *swatches[] = {"#ff696e", "#ffcf52", "#58df90", "#5edafa", "#f9fcfe",
                                         "#ef7bce", "#e4a7ff", "#8fb0ff", "#67e0dd"};
        for (int i = 0; i < 9; ++i) {
            int x = 12 + i % 3 * 14, y = 12 + i / 3 * 14;
            auto tone = pick(swatches[i]);
            rect(x, y + 1, 12, 12, 3.8, QColor(15, 18, 65, 65));
            rect(x, y, 12, 12, 3.8, grad(tone.lighter(114), tone, y, y + 12));
            rect(x + 2, y + .6, 8, 1, 1, QColor(255, 255, 255, 149));
        }
    } else if (name == "Notes") {
        rect(0, 0, 64, 20, 0, grad(pick("#ffe966"), pick("#ffbd08"), 1, 20));
        rect(0, 19, 64, 46, 0, grad(white, pick("#edeff3"), 19, 63));
        rect(0, 19, 64, 4, 0, grad(QColor(125, 75, 30, 52), Qt::transparent, 19, 23));
        for (int x = 4; x < 62; x += 4)
            rect(x, 23, 2.4, 1.1, .55, pick("#b0b6be"));
        for (int y : {31, 41, 51, 61})
            rect(0, y, 64, 1.05, 0, pick("#cdd2dc"));
    } else if (name == "Settings") {
        disc(32, 32, 26, grad(pick("#677283"), white));
        disc(32, 32, 24.6, grad(pick("#171b23"), pick("#445064")));
        QConicalGradient metal(32, 32, 30);
        for (int i = 0; i <= 8; ++i)
            metal.setColorAt(i * .125, i % 2 ? white : pick("#99a5b6"));
        p.save();
        p.translate(32, 32);
        for (int i = 0; i < 24; ++i) {
            rect(-1.5, -22.5, 3, 6.4, .7, grad(white, pick("#95a1b2"), -23, -16));
            p.rotate(15);
        }
        p.restore();
        disc(32, 32, 18.4, metal);
        disc(32, 32, 14.6, grad(pick("#121824"), pick("#414c5d")));
        p.save();
        p.translate(32, 32);
        for (int i = 0; i < 6; ++i) {
            rect(-1.8, -16, 3.6, 14, 1, grad(pick("#8794a5"), white, -15, -4));
            p.rotate(60);
        }
        p.restore();
        disc(32, 32, 8, metal);
        disc(32, 32, 4.7, ink);
    } else if (name == "Preview") {
        p.save();
        p.translate(29, 29);
        p.rotate(-9);
        rect(-20, -17, 40, 35, 4, white);
        rect(-18, -15, 36, 30, 3, grad(pick("#3c9afa"), pick("#c9eeff"), -15, 12));
        disc(7, -7, 4, pick("#ffdf72"));
        p.setBrush(pick("#128595"));
        p.drawPolygon(QPolygon{{-18, 10}, {-6, -6}, {7, 14}, {-18, 14}});
        p.setBrush(pick("#1263bf"));
        p.drawPolygon(QPolygon{{-9, 14}, {7, 1}, {18, 11}, {18, 15}, {-9, 15}});
        p.restore();
        pen(ink, 6);
        p.drawLine(44, 43, 53, 52);
        disc(37, 36, 12, ink);
        disc(37, 36, 10.5, white);
        disc(37, 36, 8.5, grad(pick("#b4effc"), pick("#127bc5"), 28, 44));
        pen(white, 1.5);
        p.drawArc(31, 30, 12, 12, 95 * 16, 65 * 16);
    } else if (name == "Capture") {
        pen(white, 3);
        p.save();
        p.translate(32, 32);
        for (int i = 0; i < 4; i++) {
            p.drawPolyline(QPolygon{{-19, -10}, {-19, -16}, {-17, -18}, {-11, -18}});
            p.rotate(90);
        }
        p.restore();
        QConicalGradient prism(32, 32, 105);
        int stop = 0;
        for (const auto color :
             {"#ed6dff", "#6f84ff", "#6deaff", "#75ff9d", "#ffe271", "#ff656d", "#ed6dff"})
            prism.setColorAt(stop++ / 6., pick(color));
        disc(32, 32, 16, prism);
        disc(32, 32, 11, ink);
        disc(32, 32, 8.5, grad(pick("#ff9a80"), pick("#ff344d"), 23, 41));
    } else if (name == "Software") {
        for (int dy : {1, 0}) {
            pen(dy ? QColor(0, 31, 100, 75) : white, 5.5);
            p.drawLine(16, 49 + dy, 18, 46 + dy);
            p.drawLine(23, 37 + dy, 36, 14 + dy);
            p.drawLine(28, 14 + dy, 30, 18 + dy);
            p.drawLine(35, 27 + dy, 48, 49 + dy);
            p.drawLine(12, 39 + dy, 33, 39 + dy);
            p.drawLine(42, 39 + dy, 52, 39 + dy);
        }
    } else if (name == "Disks") {
        rect(10, 10, 44, 45, 8, grad(white, pick("#aab3c5"), 10, 54));
        rect(11, 42, 42, 12, 5, ink);
        disc(31, 26, 14, pick("#5c7089"));
        QConicalGradient spin(31, 26, 28);
        for (int i = 0; i <= 4; ++i)
            spin.setColorAt(i * .25, i % 2 ? white : pick("#94adcf"));
        disc(31, 26, 12.8, spin);
        disc(31, 26, 5, ink);
        disc(31, 26, 2.6, white);
        pen(pick("#485169"), 3);
        p.drawLine(47, 34, 38, 28);
        disc(44, 48, 2.2, pick("#3be7b2"));
    } else {
        rect(16, 19, 32, 34, 6, grad(white, pick("#ccdaea")));
        rect(13, 14, 38, 6, 3, white);
        rect(25, 10, 14, 5, 2, white);
        for (int x : {24, 32, 40})
            rect(x - 1.3, 24, 2.6, 23, 1.3, pick("#8291a9"));
    }
    p.save();
    p.translate(1.5, 1.5);
    p.scale(.953, .953);
    p.strokePath(tile, QPen(grad(QColor(255, 255, 255, 120), QColor(255, 255, 255, 12)), .85));
    p.restore();
    p.setClipping(false);
    p.strokePath(tile, QPen(grad(QColor(255, 255, 255, 222), QColor(34, 50, 75, 65)), 1.15));
    p.end();
    return QIcon(pm);
}

QIcon glyph(QString name, int size) {
    auto settings = prefs();
    return styledGlyph(
        name, size, iconAppearance(settings.value("iconStyle", "default").toString()),
        name.section('.', 0, 0) == "folder"
            ? accents.value(settings.value("folderColor", "blue").toString(), accentColor())
            : accentColor(),
        tintLevel());
}

void exportLauncherIcons() {
    // Apps uses a separate DanaKit ABI. Share only rendered user-local assets.
    auto dir = QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + "/danaos/icons";
    if (!QDir().mkpath(dir))
        return;
    for (auto name : {"Apps", "Settings", "Capture", "Disks", "Software", "Preview", "Notes", "Delver",
                      "Terminal", "TerminalClient", "TerminalServer"}) {
        QSaveFile out(dir + "/org.danaos." + name + ".png");
        if (out.open(QIODevice::WriteOnly) && glyph(name, 128).pixmap(128).save(&out, "PNG"))
            out.commit();
    }
}
} // namespace DK
