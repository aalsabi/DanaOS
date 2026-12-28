#pragma once
#include <linux/input-event-codes.h>
#include <string_view>

// Only named, local menu actions. The compositor chooses the shortcut for the
// actual focused surface. There is no public interface for key codes or text.
namespace Commands {
enum Kind : unsigned { Unknown = 0, Firefox = 1, Chrome = 2, Electron = 4, Calculator = 8, Code = 16 };
inline Kind kind(std::string_view app) {
    if (app == "firefox" || app == "firefox-esr" || app == "Firefox" || app == "org.mozilla.firefox")
        return Firefox;
    if (app == "chromium" || app == "Chromium" || app == "chromium-browser" ||
        app == "org.chromium.Chromium" || app == "google-chrome" || app == "Google-chrome" ||
        app == "com.google.Chrome" || app == "brave-browser" || app == "com.brave.Browser" ||
        app == "microsoft-edge" || app == "com.microsoft.Edge" || app == "google-chrome-stable" ||
        app == "Brave-browser" || app == "Microsoft-edge")
        return Chrome;
    if (app == "Electron" || app == "electron")
        return Electron;
    if (app == "code" || app == "Code" || app == "code-oss" || app == "com.visualstudio.code" ||
        app == "VSCodium" || app == "codium" || app == "com.vscodium.codium")
        return Code;
    if (app == "org.gnome.Calculator" || app == "gnome-calculator")
        return Calculator;
    return Unknown;
}
enum Mod : unsigned { Control = 1, Shift = 2, Alt = 4 };
struct Entry {
    unsigned apps;
    const char *name, *group, *label, *arabic, *shortcut;
    unsigned key, mods = Control;
};
inline constexpr unsigned Browsers = Firefox | Chrome;
inline constexpr Entry actions[] = {
    {Browsers, "newTab", "File", "New Tab", "لسان جديد", "Ctrl+T", KEY_T},
    {Browsers | Calculator, "newWindow", "File", "New Window", "نافذة جديدة", "Ctrl+N", KEY_N},
    {Firefox, "privateWindow", "File", "New Private Window", "نافذة خاصة جديدة", "Ctrl+Shift+P", KEY_P,
     Control | Shift},
    {Chrome, "privateWindow", "File", "New Incognito Window", "نافذة تصفّح متخفٍّ جديدة", "Ctrl+Shift+N",
     KEY_N, Control | Shift},
    {Code, "newFile", "File", "New Text File", "ملف نصي جديد", "Ctrl+N", KEY_N},
    {Code, "quickOpen", "File", "Quick Open…", "فتح سريع…", "Ctrl+P", KEY_P},
    {Browsers | Code, "openFile", "File", "Open File…", "فتح ملف…", "Ctrl+O", KEY_O},
    {Browsers, "print", "File", "Print…", "طباعة…", "Ctrl+P", KEY_P},
    {Browsers | Code | Electron, "find", "Edit", "Find…", "بحث…", "Ctrl+F", KEY_F},
    {Browsers | Electron | Code | Calculator, "selectAll", "Edit", "Select All", "تحديد الكل", "Ctrl+A",
     KEY_A},
    {Browsers | Electron | Code, "zoomIn", "View", "Zoom In", "تكبير", "Ctrl++", KEY_EQUAL},
    {Browsers | Electron | Code, "zoomOut", "View", "Zoom Out", "تصغير العرض", "Ctrl+−", KEY_MINUS},
    {Browsers | Electron, "normalSize", "View", "Actual Size", "الحجم الفعلي", "Ctrl+0", KEY_0},
    {Browsers | Electron, "reload", "View", "Reload", "إعادة التحميل", "Ctrl+R", KEY_R},
    {Code, "palette", "View", "Command Palette…", "لوحة الأوامر…", "Ctrl+Shift+P", KEY_P,
     Control | Shift},
    {Code, "sidebar", "View", "Toggle Side Bar", "إظهار الشريط الجانبي أو إخفاؤه", "Ctrl+B", KEY_B},
    {Code, "explorer", "View", "Explorer", "المستكشف", "Ctrl+Shift+E", KEY_E, Control | Shift},
    {Browsers, "address", "Go", "Open Location…", "فتح عنوان…", "Ctrl+L", KEY_L},
    {Browsers, "back", "Go", "Back", "رجوع", "Alt+←", KEY_LEFT, Alt},
    {Browsers, "forward", "Go", "Forward", "تقدم", "Alt+→", KEY_RIGHT, Alt},
    {Browsers, "downloads", "Go", "Downloads", "التنزيلات", "Ctrl+J", KEY_J},
    {Firefox, "history", "History", "Show All History", "عرض السجل بالكامل", "Ctrl+Shift+H", KEY_H,
     Control | Shift},
    {Chrome, "history", "History", "Show History", "عرض السجل", "Ctrl+H", KEY_H},
    {Firefox, "bookmarks", "Bookmarks", "Show Bookmarks", "عرض الإشارات المرجعية", "Ctrl+B", KEY_B},
    {Chrome, "bookmarks", "Bookmarks", "Bookmark Manager", "مدير الإشارات المرجعية", "Ctrl+Shift+O",
     KEY_O, Control | Shift},
    {Browsers, "previousTab", "Tab", "Previous Tab", "اللسان السابق", "Ctrl+PgUp", KEY_PAGEUP},
    {Browsers, "nextTab", "Tab", "Next Tab", "اللسان التالي", "Ctrl+PgDn", KEY_PAGEDOWN},
    {Browsers, "reopen", "Tab", "Reopen Closed Tab", "إعادة فتح آخر لسان", "Ctrl+Shift+T", KEY_T,
     Control | Shift},
    {Calculator, "preferences", "App", "Preferences…", "التفضيلات…", "Ctrl+,", KEY_COMMA},
    {Calculator, "shortcuts", "Help", "Keyboard Shortcuts", "اختصارات لوحة المفاتيح", "Ctrl+?",
     KEY_SLASH, Control | Shift},
};
inline const Entry *lookup(Kind type, std::string_view name) {
    for (auto &e : actions)
        if ((e.apps & type) && e.name == name)
            return &e;
    return nullptr;
}
} // namespace Commands
