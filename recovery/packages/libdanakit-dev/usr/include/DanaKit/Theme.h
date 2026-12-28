// DanaKit — the single source of metrics, colours, materials and motion.
#pragma once
#include "Core.h"

namespace Dana {

enum class Weight { Regular = 400, Medium = 500, Semibold = 600, Bold = 700 };
struct Font { double size = 13; Weight weight = Weight::Regular; bool monospace = false; };

/// Logical-point metrics. Values are design estimates unless docs/parity.md says otherwise.
struct Metrics {
    double windowRadius = 16, toolbarWindowRadius = 26;
    double titlebarHeight = 32, toolbarHeight = 52;
    double trafficSize = 14, trafficSpacing = 23, trafficInset = 19;
    double sidebarWidth = 208, rowHeight = 24, sidebarRowHeight = 32;
    double controlHeight = 28, controlRadius = 8;
    double menuBarHeight = 30, menuRadius = 12, menuItemHeight = 24;
    double dockIcon = 52, dockPadding = 8, dockRadius = 24, dockMargin = 6;
};
struct Motion {
    int windowOpen = 220, minimize = 420, menuFade = 120, press = 90, sheet = 260, dockHide = 240, dockZoom = 110;
};

class DANA_API Theme {
public:
    /// Bumped whenever a token is added, removed or changes meaning.
    static constexpr int tokensVersion = 1;
    static const Theme& current();
    static Signal<>& changed();

    bool dark = false, reduceMotion = false, reduceTransparency = false, increaseContrast = false, economy = false;
    double textScale = 1.0;
    double glassTint = 0.35; ///< 0 = ultraclear, 1 = fully tinted
    Metrics metrics;
    Motion motion;

    Color accent, onAccent;
    Color window, sidebar, content, contentAlternate, toolbar;
    Color text, textSecondary, textTertiary, separator;
    Color control, controlPressed, controlBorder, field;
    Color menu, glass, glassEdge, glassHighlight, shadow, danger;
    Color selection, selectionInactive;
    Color trafficClose, trafficMinimize, trafficZoom, trafficInactive;

    /// Milliseconds after applying Reduce Motion.
    int duration(int ms) const { return reduceMotion ? 0 : ms; }
    Font body(Weight w = Weight::Regular) const { return {13 * textScale, w}; }
    /// Token export consumed by the compositor plugin, which must not load the widget library.
    std::string exportJson() const;
};

} // namespace Dana
