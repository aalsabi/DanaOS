#pragma once
#include "paint.hpp"

namespace Frame {
inline void rounded(cairo_t *cr, double x, double y, double w, double h, double r) {
    cairo_new_sub_path(cr);
    cairo_arc(cr, x + w - r, y + r, r, -M_PI_2, 0);
    cairo_arc(cr, x + w - r, y + h - r, r, 0, M_PI_2);
    cairo_arc(cr, x + r, y + h - r, r, M_PI_2, M_PI);
    cairo_arc(cr, x + r, y + r, r, M_PI, M_PI * 1.5);
    cairo_close_path(cr);
}

inline cairo_surface_t *layoutMenu(double scale, Button hover, bool tiled, bool rtl) {
    const char *en[] = {"Full Screen", tiled ? "Restore Size" : "Fill", "Left Half", "Right Half"};
    const char *ar[] = {"ملء الشاشة", tiled ? "استعادة الحجم" : "ملء المساحة", "النصف الأيسر",
                        "النصف الأيمن"};
    bool dark = isDark();
    bool contrast = highContrast();
    auto surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, std::lround(MenuWidth * scale),
                                              std::lround(MenuHeight * scale));
    if (cairo_surface_status(surface) != CAIRO_STATUS_SUCCESS)
        return surface;
    auto cr = cairo_create(surface);
    cairo_scale(cr, scale, scale);
    for (int i = 5; i; --i) {
        rounded(cr, 6 - i, 6 - i, MenuWidth - 12 + 2 * i, MenuHeight - 12 + 2 * i, 16 + i);
        cairo_set_source_rgba(cr, .04, .06, .1, .045);
        cairo_fill(cr);
    }
    rounded(cr, 6, 1, MenuWidth - 12, MenuHeight - 8, 16);
    double light = dark ? .175 : .97;
    cairo_set_source_rgba(cr, light, light + .014, light + .026, contrast ? 1 : .94);
    cairo_fill_preserve(cr);
    cairo_set_source_rgba(cr, 1, 1, 1, dark ? .26 : .87);
    cairo_set_line_width(cr, 1.2);
    cairo_stroke(cr);

    auto text = pango_cairo_create_layout(cr);
    auto font = pango_font_description_from_string("Inter Medium");
    pango_font_description_set_absolute_size(font, 14 * PANGO_SCALE);
    pango_layout_set_font_description(text, font);
    for (int index = 0; index < 4; ++index) {
        Button id = Button(FullScreen + index);
        int top = 6 + RowHeight * index;
        if (hover == id) {
            rounded(cr, 11, top + 1, MenuWidth - 22, RowHeight - 2, 10);
            cairo_set_source_rgb(cr, .10, .51, .98);
            cairo_fill(cr);
        }
        double ink = hover == id || dark ? .98 : .105;
        cairo_set_source_rgb(cr, ink, ink, ink + .018);
        int x = rtl ? MenuWidth - 42 : 23;
        int y = top + 9;
        rounded(cr, x, y, 19, 14, 3);
        cairo_set_line_width(cr, 1.45);
        cairo_stroke(cr);
        if (id == FullScreen) {
            for (int corner : {0, 1}) {
                cairo_save(cr);
                cairo_translate(cr, x + 9.5, y + 7);
                cairo_rotate(cr, M_PI * corner);
                cairo_move_to(cr, -6, 0);
                cairo_line_to(cr, -6, -4);
                cairo_line_to(cr, -1, -4);
                cairo_close_path(cr);
                cairo_fill(cr);
                cairo_restore(cr);
            }
        } else {
            rounded(cr, x + (id == Right ? 10 : 2), y + 2, id == Fill ? 15 : 7, 10, 1);
            cairo_fill(cr);
        }
        pango_layout_set_text(text, rtl ? ar[index] : en[index], -1);
        int w = 0, h = 0;
        pango_layout_get_pixel_size(text, &w, &h);
        cairo_move_to(cr, rtl ? MenuWidth - 54 - w : 54, top + (RowHeight - h) / 2.);
        pango_cairo_show_layout(cr, text);
    }
    pango_font_description_free(font);
    g_object_unref(text);
    cairo_destroy(cr);
    cairo_surface_flush(surface);
    return surface;
}
} // namespace Frame
