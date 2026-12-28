#pragma once
#include <cstdlib>
namespace Frame {
// Before the shell publishes a mode, use the defaults set by dana-session.
inline int mode = -1;
inline bool isRTL() {
    return mode < 0 ? std::getenv("DANA_FRAME_RTL") != nullptr : bool(mode & 2);
}
inline bool isDark() {
    return mode < 0 ? std::getenv("DANA_FRAME_DARK") != nullptr : bool(mode & 1);
}
inline bool highContrast() {
    return mode < 0 ? std::getenv("DANA_FRAME_CONTRAST") != nullptr : bool(mode & 4);
}
inline int logicalX(int width, int x) {
    return isRTL() ? width - x : x;
}
constexpr int Height = 38, Border = 3, First = 18, Gap = 21, Radius = 7;
enum Button { None, Close, Minimize, Zoom, FullScreen, Fill, Left, Right };
constexpr int MenuWidth = 228, RowHeight = 32, MenuHeight = 4 * RowHeight + 16;
inline Button option(int x, int y) {
    int pos = y - Height - 6;
    if (x < 10 || x >= MenuWidth - 10 || pos < 0 || pos >= 4 * RowHeight)
        return None;
    return Button(FullScreen + pos / RowHeight);
}
inline Button at(int slot, bool dialog) {
    if (slot == 0)
        return Close;
    if (slot == 1)
        return dialog ? Zoom : Minimize;
    if (slot == 2 && !dialog)
        return Zoom;
    return None;
}
inline Button button(int width, int x, int y, bool dialog) {
    x = logicalX(width, x);
    if (y < 9 || y >= 30 || x < First - 10)
        return None;
    int i = (x - First + 10) / Gap;
    return First + i * Gap + 10 <= width - Border ? at(i, dialog) : None;
}
} // namespace Frame
