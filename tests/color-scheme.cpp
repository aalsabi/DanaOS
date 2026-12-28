#include "../shell/ColorScheme.hpp"
#include <gio/gio.h>
#include <iostream>
int main() {
    // Always isolate this test, including when run outside CTest.
    g_setenv("GSETTINGS_BACKEND", "memory", true);
    auto settings = g_settings_new("org.gnome.desktop.interface");
    auto value = [&] {
        auto user = g_settings_get_user_value(settings, "color-scheme");
        std::string color = user ? g_variant_get_string(user, nullptr) : "";
        if (user)
            g_variant_unref(user);
        return color;
    };
    std::string managed;
    auto apply = [&](bool enabled, bool dark) {
        managed = DK::publishColorScheme(managed, enabled, dark);
    };
    apply(true, true);
    if (value() != "prefer-dark" || value() != managed)
        return 1;
    apply(true, false);
    if (!value().empty() || !managed.empty())
        return 2;
    apply(true, true);
    apply(false, true);
    if (!value().empty() || !managed.empty())
        return 3;
    g_settings_set_string(settings, "color-scheme", "prefer-light");
    apply(true, true);
    if (value() != "prefer-light" || !managed.empty())
        return 4;
    g_settings_reset(settings, "color-scheme");
    apply(true, true);
    g_settings_set_string(settings, "color-scheme", "default");
    apply(false, false);
    if (value() != "default" || !managed.empty())
        return 5;
    g_object_unref(settings);
    std::cout << "PASS dark, light, opt-out, existing and subsequently modified preferences\n";
}
