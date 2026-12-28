#pragma once
#include <QPainter>

// Only render a local symbol. A menu label never selects an action to execute.
inline void paintCommandSymbol(QPainter *p, QPoint center, QColor ink, const QString &key) {
    if (key.isEmpty())
        return;
    p->save();
    p->setRenderHint(QPainter::Antialiasing);
    p->translate(center);
    p->setBrush(Qt::NoBrush);
    p->setPen(QPen(ink, 1.45, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    auto line = [&](int x1, int y1, int x2, int y2) { p->drawLine(x1, y1, x2, y2); };
    if (key == "newTab" || key == "newFile" || key == "newWindow") {
        p->drawRoundedRect(QRectF(-7, -6, 14, 12), 3, 3);
        if (key == "newWindow") {
            line(-7, -2, 7, -2);
            line(-4, -4, -4, -4);
        } else {
            line(-3, 0, 3, 0);
            line(0, -3, 0, 3);
        }
    } else if (key == "privateWindow") {
        p->drawRoundedRect(QRectF(-5.5, -1, 11, 8), 2, 2);
        p->drawArc(QRectF(-3.5, -7, 7, 11), 0, 180 * 16);
        line(0, 2, 0, 4);
    } else if (key == "find" || key == "address" || key == "quickOpen") {
        p->drawEllipse(QPointF(-1.5, -1.5), 5, 5);
        line(2, 2, 7, 7);
    } else if (key == "history") {
        p->drawEllipse(QPointF(), 6.5, 6.5);
        line(0, -4, 0, 0);
        line(0, 0, 3, 2);
    } else if (key == "bookmarks") {
        p->drawPolygon(QPolygon{{-5,-6},{5,-6},{5,7},{0,3},{-5,7}});
    } else if (key == "zoomIn" || key == "zoomOut" || key == "normalSize") {
        p->drawEllipse(QPointF(), 6.6, 6.6);
        line(-3, 0, 3, 0);
        if (key == "zoomIn")
            line(0, -3, 0, 3);
        if (key == "normalSize")
            line(-3, 3, 3, 3);
    } else if (key == "back" || key == "forward" || key == "downloads") {
        if (key == "downloads") {
            line(-6, 7, 6, 7);
            p->rotate(90);
            p->translate(-1, 0);
        }
        if (key == "back")
            p->scale(-1, 1);
        line(-6, 0, 6, 0);
        line(2, 4, 6, 0);
        line(2, -4, 6, 0);
    } else if (key == "reload") {
        p->drawArc(QRectF(-6, -6, 12, 12), 40*16, 297*16);
        line(5,-4,5,-8);
        line(5,-4,1,-4);
    } else if (key == "openFile" || key == "explorer") {
        p->drawPolygon(QPolygon{{-7,-5},{-2,-5},{0,-3},{7,-3},{7,5},{-7,5}});
        line(-7,-1,7,-1);
    } else if (key == "print") {
        p->drawRoundedRect(QRectF(-7,-3,14,7),2,2);
        p->drawRect(QRectF(-4,-7,8,4));
        p->drawRect(QRectF(-4,1,8,6));
    }
    p->restore();
}
