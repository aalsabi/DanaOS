#include "ColorScheme.hpp"
#include <gio/gio.h>

namespace DK {
std::string publishColorScheme(const std::string &previous, bool enabled, bool dark) {
    constexpr auto key = "color-scheme";
    auto source = g_settings_schema_source_get_default();
    if (!source)
        return previous;
    g_autoptr(GSettingsSchema) schema =
        g_settings_schema_source_lookup(source, "org.gnome.desktop.interface", true);
    if (!schema || !g_settings_schema_has_key(schema, key))
        return previous;
    g_autoptr(GSettings) settings = g_settings_new_full(schema, nullptr, nullptr);
    g_autoptr(GVariant) user = g_settings_get_user_value(settings, key);
    if (user && previous != g_variant_get_string(user, nullptr))
        return {}; // A pre-existing preference or an external change takes priority.
    if (!g_settings_is_writable(settings, key))
        return previous;

    // The per-login schema may still default to dark after switching to light.
    g_autoptr(GVariant) fallback = g_settings_get_default_value(settings, key);
    const bool darkDefault = fallback && g_str_equal(g_variant_get_string(fallback, nullptr), "prefer-dark");
    const std::string wanted = !enabled ? "" : dark ? "prefer-dark" : darkDefault ? "prefer-light" : "";
    if (wanted.empty()) {
        if (user)
            g_settings_reset(settings, key);
        return {};
    }
    if (user && wanted == previous)
        return previous;
    return g_settings_set_string(settings, key, wanted.c_str()) ? wanted : previous;
}
} // namespace DK
