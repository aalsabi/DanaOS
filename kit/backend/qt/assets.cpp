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
    static const QMap<QString, QPair<QColor, QColor>> colors{
        {"Delver", {"#298de2", "#123780"}}, {"Apps", {"#12c4c0", "#1849ac"}},
        {"Notes", {"#ffbc67", "#d14d31"}}, {"Settings", {"#657db2", "#202a58"}},
        {"Capture", {"#ff7878", "#a12e74"}}, {"Software", {"#27ccb9", "#07676e"}},
        {"Preview", {"#ab8cff", "#503c9b"}}, {"Disks", {"#358ca7", "#183665"}},
        {"Camera", {"#20bfba", "#26377c"}}, {"Trash", {"#f0f6ff", "#8093a9"}}};
    if (!folder) {
        auto tones = colors.value(name, {QColor("#66758c"), QColor("#191f2c")});
        QColor top = tones.first, bottom = tones.second;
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
    // Dana's pearl and tidal curves share a 64-unit grid across the dock,
    // launcher and exported package icons.
    auto pearl = [&](qreal x, qreal y, qreal r) {
        disc(x, y + .13 * r, r * 1.05, QColor(5, 34, 76, 56));
        QRadialGradient nacre(x - r * .34, y - r * .46, 1.58 * r);
        nacre.setColorAt(0, Qt::white);
        nacre.setColorAt(.32, pick("#fffaf2"));
        nacre.setColorAt(.56, pick("#e2faff"));
        nacre.setColorAt(.79, pick("#b0c9ea"));
        nacre.setColorAt(.94, pick("#ead9fd"));
        nacre.setColorAt(1, white);
        disc(x, y, r, nacre);
        pen(QColor(255, 255, 255, 160), qMax(.45, r * .07));
        p.drawEllipse(QPointF(x, y), r, r);
    };
    auto wave = [&](qreal y, QColor color) {
        QPainterPath path;
        path.moveTo(-1, y);
        path.cubicTo(21, y - 19, 40, y + 11, 65, y - 11);
        path.lineTo(65, 66);
        path.lineTo(-1, 66);
        path.closeSubpath();
        p.fillPath(path, color);
    };
    auto star = [&](qreal x, qreal y, qreal r) {
        p.save();
        p.translate(x, y);
        p.scale(r, r);
        QPainterPath shine;
        shine.moveTo(0, -1);
        shine.quadTo(.11, -.11, 1, 0);
        shine.quadTo(.11, .11, 0, 1);
        shine.quadTo(-.11, .11, -1, 0);
        shine.quadTo(-.11, -.11, 0, -1);
        p.fillPath(shine, white);
        p.restore();
    };
    if (colors.contains(name) && name != "Trash") {
        wave(51, QColor(14, 25, 89, 37));
        wave(57, QColor(255, 255, 255, 38));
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
        QPainterPath flap;
        flap.moveTo(8, 44);
        flap.lineTo(8, 19);
        flap.quadTo(8, 13, 14, 13);
        flap.lineTo(24, 13);
        flap.cubicTo(28, 13, 29, 19, 34, 19);
        flap.lineTo(50, 19);
        flap.quadTo(56, 19, 56, 25);
        flap.lineTo(56, 44);
        p.fillPath(flap, grad(pick("#ffdc88"), pick("#e6854e"), 14, 42));
        rect(11, 22, 42, 24, 4, pick("#c6eafd"));
        rect(12, 25, 40, 22, 3, white);
        QPainterPath cover;
        cover.moveTo(8, 30);
        cover.cubicTo(25, 24, 33, 39, 56, 27);
        cover.lineTo(56, 45);
        cover.quadTo(56, 52, 49, 52);
        cover.lineTo(15, 52);
        cover.quadTo(8, 52, 8, 45);
        cover.closeSubpath();
        p.fillPath(cover.translated(0, 2), QColor(9, 35, 88, 80));
        p.fillPath(cover, grad(pick("#92fff3"), pick("#18bccb"), 27, 52));
        p.save();
        p.setClipPath(cover);
        wave(49, pick("#0a91a5"));
        p.restore();
        pearl(39, 39, 6.5);
        star(47.5, 31, 3.7);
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
        // An open shell with six nacre petals and a pearl at its centre.
        p.save();
        p.translate(32, 32);
        for (int i = 0; i < 6; ++i) {
            QColor c = pick(i % 2 ? "#b9eaff" : "#94fff3");
            rect(-5.3, -23, 10.6, 14.6, 5.3, grad(white, c, -23, -9));
            p.rotate(60);
        }
        p.restore();
        pearl(32, 32, 6.3);
    } else if (name == "Notes") {
        p.save();
        p.translate(32, 32);
        p.rotate(-8);
        rect(-20, -19, 40, 42, 6, QColor(79, 24, 6, 44));
        rect(-19, -21, 38, 42, 5, grad(white, pick("#fff2d4"), -21, 21));
        rect(-12, -10, 17, 3, 1.5, pick("#af462c"));
        rect(-12, -3, 23, 2.6, 1.3, pick("#d18c58"));
        rect(-12, 4, 14, 2.6, 1.3, pick("#d18c58"));
        p.restore();
        p.save();
        p.translate(44, 38);
        p.rotate(34);
        rect(-4, -17, 8, 31, 3, grad(pick("#24566a"), ink, -17, 14));
        rect(-4, -12, 8, 2.6, 0, pick("#76f4dc"));
        p.setPen(Qt::NoPen);
        p.setBrush(ink);
        p.drawPolygon(QPolygon{{-4, 12}, {0, 19}, {4, 12}});
        p.restore();
    } else if (name == "Settings") {
        for (int i = 0; i < 3; ++i) {
            int y = 17 + i * 15;
            rect(11, y - 3, 42, 6, 3, QColor(3, 20, 66, 100));
            rect(12, y - 2, i == 1 ? 29 : 14, 4, 2, pick("#82f3e3"));
            pearl(i == 1 ? 42 : 24, y, 6);
        }
    } else if (name == "Preview") {
        p.save();
        p.translate(32, 32);
        p.rotate(9);
        rect(-20, -17, 40, 36, 6, QColor(14, 45, 106, 76));
        rect(-20, -19, 40, 36, 6, pick("#86efff"));
        p.rotate(-16);
        rect(-22, -15, 44, 35, 5, white);
        rect(-19, -12, 38, 28, 3, grad(pick("#366bc0"), pick("#88eee8"), -12, 14));
        pearl(7, -3, 5);
        QPainterPath hills;
        hills.moveTo(-19, 9);
        hills.quadTo(-10, -6, 0, 5);
        hills.quadTo(8, 14, 19, 5);
        hills.lineTo(19, 13);
        hills.quadTo(19, 16, 16, 16);
        hills.lineTo(-16, 16);
        hills.quadTo(-19, 16, -19, 13);
        p.fillPath(hills, pick("#125b79"));
        p.restore();
    } else if (name == "Camera") {
        p.setPen(Qt::NoPen);
        p.setBrush(white);
        p.drawRoundedRect(QRectF(21, 13, 22, 13), 5, 5);
        p.drawRoundedRect(QRectF(8, 19, 48, 31), 8, 8);
        disc(32, 34, 13, pick("#123560"));
        disc(32, 34, 10, grad(pick("#18cdc5"), pick("#3455a8"), 24, 44));
        disc(32, 34, 6, pick("#102049"));
        disc(29, 30, 3, white);
        disc(49, 25, 2, pick("#129d9a"));
    } else if (name == "Capture") {
        for (int i = 0; i < 4; ++i) {
            p.save();
            p.translate(32, 32);
            p.rotate(i * 90);
            pen(white, 4);
            QPainterPath corner;
            corner.moveTo(-20, -10);
            corner.lineTo(-20, -14);
            corner.quadTo(-20, -20, -14, -20);
            corner.lineTo(-10, -20);
            p.drawPath(corner);
            p.restore();
        }
        disc(32, 32, 14.5, QColor(58, 8, 53, 98));
        disc(32, 32, 12.5, grad(pick("#fff0d8"), pick("#ff9c86"), 20, 44));
        disc(32, 32, 8.5, pick("#ab214d"));
        star(30, 29, 4.5);
    } else if (name == "Software") {
        // A shopping bag with a pearl clasp and layered wave pocket.
        pen(white, 3.8);
        p.drawRoundedRect(QRectF(22, 10, 20, 25), 10, 10);
        QPainterPath bag;
        bag.moveTo(18, 21);
        bag.lineTo(46, 21);
        bag.quadTo(50, 21, 50.5, 26);
        bag.lineTo(53, 46);
        bag.quadTo(54, 54, 46, 54);
        bag.lineTo(18, 54);
        bag.quadTo(10, 54, 11, 46);
        bag.lineTo(13.5, 26);
        bag.quadTo(14, 21, 18, 21);
        p.fillPath(bag.translated(0, 1.8), QColor(8, 33, 70, 65));
        p.fillPath(bag, grad(white, pick("#9af5e8"), 21, 54));
        p.save();
        p.setClipPath(bag);
        wave(47, pick("#239a9e"));
        wave(52, pick("#10667e"));
        disc(32, 36, 8, pick("#13677a"));
        pearl(32, 36, 5.8);
        p.restore();
    } else if (name == "Disks") {
        for (int i = 2; i >= 0; --i) {
            int y = 10 + i * 12;
            rect(12, y + 7, 40, 12, 5, grad(pick("#93d6e5"), pick("#4594b5"), y + 7, y + 19));
            p.drawEllipse(QRectF(12, y + 5, 40, 16));
            p.setBrush(grad(white, pick("#c5e6f2"), y, y + 15));
            p.drawEllipse(QRectF(12, y, 40, 15));
            disc(43, y + 15, 1.65, pick("#8affdf"));
        }
        p.setBrush(pick("#2d557c"));
        p.drawEllipse(QRectF(26, 15, 12, 5));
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
    for (auto name : {"Apps", "Settings", "Capture", "Camera", "Disks", "Software", "Preview", "Notes", "Delver",
                      "Terminal", "TerminalClient", "TerminalServer"}) {
        QSaveFile out(dir + "/org.danaos." + name + ".png");
        if (out.open(QIODevice::WriteOnly) && glyph(name, 128).pixmap(128).save(&out, "PNG"))
            out.commit();
    }
}
} // namespace DK
