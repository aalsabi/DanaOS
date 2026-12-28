#pragma once
#include <cairo.h>
#include <pango/pangocairo.h>
#include "frame.hpp"
namespace Frame {
inline cairo_surface_t *paint(int pixels, int height, int width, const std::string &title, bool active,
                              bool tiled, bool dialog, Button hover, Button pressed) {
    auto surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, pixels, height);
    if (cairo_surface_status(surface) != CAIRO_STATUS_SUCCESS)
        return surface;
    auto cr = cairo_create(surface);
    cairo_scale(cr, double(pixels) / width, double(height) / Height);
    const bool dark = isDark();
    const bool contrast = highContrast();
    auto r = tiled ? 0.0 : std::min(18.0, width * .5);
    cairo_move_to(cr, 0, Height);
    cairo_line_to(cr, 0, r);
    cairo_arc(cr, r, r, r, M_PI, M_PI * 1.5);
    cairo_arc(cr, width - r, r, r, M_PI * 1.5, M_PI * 2);
    cairo_line_to(cr, width, Height);
    cairo_close_path(cr);
    auto fill = cairo_pattern_create_linear(0, 0, 0, Height);
    double light = dark ? .18 : .975;
    if (!active)
        light += dark ? .04 : -.025;
    cairo_pattern_add_color_stop_rgba(fill, 0, light + .04, light + .04, light + .06, contrast ? 1 : .97);
    cairo_pattern_add_color_stop_rgba(fill, .42, light, light + .008, light + .024, contrast ? 1 : .9);
    cairo_pattern_add_color_stop_rgba(fill, 1, light - .028, light - .018, light, contrast ? 1 : .96);
    cairo_set_source(cr, fill);
    cairo_fill_preserve(cr);
    cairo_pattern_destroy(fill);
    cairo_set_source_rgba(cr, 1, 1, 1, dark ? .18 : .72);
    cairo_set_line_width(cr, 1);
    cairo_stroke(cr);
    // The three controls share the same hit targets on both sides of the frame.
    for (int i = 0; i < 3; i++) {
        int x = logicalX(width, First + i * Gap);
        Button id = button(width, x, Height / 2, dialog);
        if (id == None)
            continue;
        bool colored = active || hover != None || contrast;
        double a = pressed == id && hover == id ? .77 : 1.;
        if (!colored)
            cairo_set_source_rgba(cr, .51, .51, .54, .38);
        else if (id == Close)
            cairo_set_source_rgb(cr, a, .366 * a, .34 * a);
        else if (id == Minimize)
            cairo_set_source_rgb(cr, a, .74 * a, .19 * a);
        else
            cairo_set_source_rgb(cr, .16 * a, .78 * a, .25 * a);
        cairo_arc(cr, x, Height / 2, Radius, 0, 2 * M_PI);
        cairo_fill_preserve(cr);
        cairo_set_source_rgba(cr, 0, 0, 0, .14);
        cairo_set_line_width(cr, .8);
        cairo_stroke(cr);
        if (colored && !contrast) {
            auto lens = cairo_pattern_create_linear(0, Height / 2 - Radius, 0, Height / 2 + Radius);
            cairo_pattern_add_color_stop_rgba(lens, 0, 1, 1, 1, .34);
            cairo_pattern_add_color_stop_rgba(lens, .47, 1, 1, 1, 0);
            cairo_pattern_add_color_stop_rgba(lens, .87, .28, .09, .04, .1);
            cairo_pattern_add_color_stop_rgba(lens, 1, 1, 1, 1, .18);
            cairo_set_source(cr, lens);
            cairo_arc(cr, x, Height / 2, Radius - .45, 0, 2 * M_PI);
            cairo_fill(cr);
            cairo_pattern_destroy(lens);
            cairo_set_line_width(cr, .9);
            cairo_set_source_rgba(cr, 1, 1, 1, .34);
            cairo_arc(cr, x, Height / 2, Radius - 1.05, M_PI * 1.15, M_PI * 1.85);
            cairo_stroke(cr);
        }
        if (hover == None && !contrast)
            continue;
        cairo_save(cr);
        cairo_translate(cr, x, Height / 2);
        cairo_set_source_rgba(cr, .07, .04, .025, .74);
        cairo_set_line_width(cr, 1.45);
        cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
        if (id == Close) {
            cairo_move_to(cr, -2.65, -2.65);
            cairo_line_to(cr, 2.65, 2.65);
            cairo_move_to(cr, 2.65, -2.65);
            cairo_line_to(cr, -2.65, 2.65);
        } else if (id == Minimize) {
            cairo_move_to(cr, -3.25, 0);
            cairo_line_to(cr, 3.25, 0);
        } else {
            for (int k = 0; k < 2; k++) {
                cairo_move_to(cr, -3, 1);
                cairo_line_to(cr, -3, -3);
                cairo_line_to(cr, 1, -3);
                cairo_close_path(cr);
                cairo_rotate(cr, M_PI);
            }
            cairo_fill(cr);
        }
        cairo_stroke(cr);
        cairo_restore(cr);
    }
    const int margin = dialog ? 58 : 80;
    if (width > 2 * margin + 24) {
        auto layout = pango_cairo_create_layout(cr);
        auto font = pango_font_description_from_string("Inter SemiBold");
        pango_font_description_set_absolute_size(font, 13 * PANGO_SCALE);
        pango_layout_set_font_description(layout, font);
        pango_layout_set_single_paragraph_mode(layout, true);
        pango_layout_set_width(layout, (width - 2 * margin) * PANGO_SCALE);
        pango_layout_set_ellipsize(layout, PANGO_ELLIPSIZE_END);
        pango_layout_set_alignment(layout, PANGO_ALIGN_CENTER);
        auto text = g_utf8_make_valid(title.data(), title.size());
        pango_layout_set_text(layout, text, -1);
        g_free(text);
        int h = 0;
        pango_layout_get_pixel_size(layout, nullptr, &h);
        cairo_move_to(cr, margin, (Height - h) / 2);
        auto ink = dark ? .975 : .085;
        cairo_set_source_rgba(cr, ink, ink, ink + .02, (active || contrast) ? 1 : .58);
        pango_cairo_show_layout(cr, layout);
        pango_font_description_free(font);
        g_object_unref(layout);
    }
    cairo_destroy(cr);
    cairo_surface_flush(surface);
    return surface;
}
} // namespace Frame
