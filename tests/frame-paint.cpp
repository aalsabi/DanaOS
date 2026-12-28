#include <cstdint>
#include <cstring>
#include <cmath>
#include <string>
#include <cstdlib>
#include <iostream>
#include "../session/wayfire/paint.hpp"
#include "../session/wayfire/layout-menu.hpp"
int main() {
    unsetenv("DANA_FRAME_RTL");
    for (auto dark : {false, true}) {
        if (dark)
            setenv("DANA_FRAME_DARK", "1", 1);
        else
            unsetenv("DANA_FRAME_DARK");
        for (int scale : {1, 2}) {
            for (bool rtl : {false, true}) {
                auto menu = Frame::layoutMenu(scale, Frame::Left, true, rtl);
                if (cairo_surface_status(menu) != CAIRO_STATUS_SUCCESS ||
                    cairo_image_surface_get_width(menu) != Frame::MenuWidth * scale ||
                    cairo_image_surface_get_height(menu) != Frame::MenuHeight * scale)
                    return 1;
                cairo_surface_destroy(menu);
            }
            setenv("DANA_FRAME_RTL", "1", 1);
            auto arabic = Frame::paint(500 * scale, Frame::Height * scale, 500, "نافذة", true, false,
                                       false, Frame::None, Frame::None);
            uint32_t red = 0;
            std::memcpy(&red,
                        cairo_image_surface_get_data(arabic) +
                            19 * scale * cairo_image_surface_get_stride(arabic) + 4 * 482 * scale,
                        4);
            cairo_surface_destroy(arabic);
            if (((red >> 16) & 255) < 235 || ((red >> 8) & 255) > 140 ||
                Frame::button(500, 482, 19, false) != Frame::Close ||
                Frame::button(500, 18, 19, false) != Frame::None) {
                std::cerr << "RTL close control missing or wrong hit target" << std::endl;
                return 1;
            }
            unsetenv("DANA_FRAME_RTL");
            auto render = [&](bool active, Frame::Button hover) {
                auto surface =
                    Frame::paint(500 * scale, Frame::Height * scale, 500, "Test عنوان النافذة", active,
                                 false, false, hover, Frame::None);
                auto pixel = [&](int x, int y) {
                    uint32_t c = 0;
                    std::memcpy(&c,
                                cairo_image_surface_get_data(surface) +
                                    y * scale * cairo_image_surface_get_stride(surface) + 4 * x * scale,
                                4);
                    return c;
                };
                auto close = pixel(18, 19), mini = pixel(39, 19), zoom = pixel(60, 19);
                bool ok = cairo_surface_status(surface) == CAIRO_STATUS_SUCCESS && pixel(0, 0) == 0 &&
                          (pixel(111, 19) >> 24) > 200 && ((pixel(111, 19) & 255) < 128) == dark;
                if (active && hover == Frame::None)
                    ok = ok && ((close >> 16) & 255) > 235 && ((mini >> 8) & 255) > 160 &&
                         ((zoom >> 16) & 255) < 80 && ((zoom >> 8) & 255) > 160 &&
                         pixel(18, 16) != pixel(18, 22) && pixel(60, 16) != pixel(60, 22);
                if (!active && hover == Frame::None)
                    ok = ok && close == mini && close == zoom;
                if (hover == Frame::Close)
                    ok = ok && ((close >> 16) & 255) < 160;
                cairo_surface_destroy(surface);
                return ok;
            };
            if (!render(true, Frame::None) || !render(false, Frame::None) ||
                !render(true, Frame::Close))
                return 1;
        }
    }
    std::cout << "PASS frame pixels, 1x and 2x, light, dark, hover and inactive controls\n";
}
