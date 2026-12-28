#include "../session/wayfire/frame.hpp"
#include "../compat/commands.hpp"
#include <iostream>
#define CHECK(expr)                                                                                    \
    do {                                                                                               \
        if (!(expr)) {                                                                                 \
            std::cerr << #expr << '\n';                                                                \
            return 1;                                                                                  \
        }                                                                                              \
    } while (false)
int main() {
    using namespace Frame;
    CHECK(button(600, 18, 19, false) == Close);
    CHECK(button(600, 39, 19, false) == Minimize);
    CHECK(button(600, 60, 19, false) == Zoom);
    CHECK(button(600, 39, 19, true) == Zoom);
    CHECK(button(600, 60, 19, true) == None);
    CHECK(button(5, 18, 19, false) == None);
    CHECK(button(90, 75, 18, false) == None);
    CHECK(button(90, 18, 3, false) == None);
    CHECK(button(90, 18, 36, false) == None);
    CHECK(button(45, 39, 19, false) == None);
    CHECK(option(42, Height + 22) == FullScreen);
    CHECK(option(42, Height + 54) == Fill);
    CHECK(option(42, Height + 86) == Left);
    CHECK(option(42, Height + 118) == Right);
    CHECK(option(42, Height + 160) == None);
    CHECK(option(MenuWidth, Height + 8) == None);
    using namespace Commands;
    CHECK(kind("firefox-esr") == Firefox);
    CHECK(kind("org.mozilla.firefox") == Firefox);
    CHECK(kind("org.chromium.Chromium") == Chrome);
    CHECK(kind("org.chromium.Chromium.Bad") == Unknown);
    CHECK(kind("com.example.Editor") == Unknown);
    CHECK(kind("org.gnome.Calculator") == Calculator);
    CHECK(!lookup(Unknown, "newTab"));
    CHECK(!lookup(Firefox, "key"));
    CHECK(!lookup(Calculator, "newTab"));
    CHECK(!lookup(Chrome, "paste"));
    CHECK(kind("com.microsoft.Edge") == Chrome);
    CHECK(kind("codium") == Code);
    CHECK(lookup(Code, "quickOpen") && lookup(Code, "quickOpen")->key == KEY_P);
    CHECK(lookup(Chrome, "history") && lookup(Firefox, "bookmarks"));
    CHECK(lookup(Electron, "find") && !lookup(Electron, "privateWindow"));
    CHECK(lookup(Chrome, "history")->mods != lookup(Firefox, "history")->mods);
    CHECK(lookup(Firefox, "newTab"));
    CHECK(lookup(Chrome, "newTab"));
    CHECK(lookup(Chrome, "privateWindow")->key != lookup(Firefox, "privateWindow")->key);
    std::cout << "PASS frame hit testing, narrow windows, dialogs and per-application menu commands\n";
}
