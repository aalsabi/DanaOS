#pragma once
#include "native.hpp"
#include "../../tiles.hpp"
namespace DK {
inline QColor accentColor() {
    return accents.value(prefs().value("accent").toString(), accents["blue"]);
}
inline int tintLevel() {
    return qBound(0, prefs().value("glassTint", 48).toInt(), 100);
}
inline int sidebarSize() {
    return qBound(0, prefs().value("sidebarSize", 1).toInt(), 2);
}
inline bool inNightPeriod(const QTime &now, const QTime &start, const QTime &end) {
    if (!now.isValid() || !start.isValid() || !end.isValid() || start == end)
        return false;
    return start < end ? now >= start && now < end : now >= start || now < end;
}
inline bool nightScheduled() {
    auto cfg = prefs();
    return inNightPeriod(QTime::currentTime(), cfg.value("darkStart", QTime(19, 0)).toTime(),
                         cfg.value("darkEnd", QTime(7, 0)).toTime());
}
inline QString iconAppearance(QString style) {
    return resolveStyle(style, prefs());
}
QIcon styledGlyph(const QString &name, int size, const QString &style, QColor accent, int tint);
void exportLauncherIcons();
} // namespace DK
