// DanaKit — painting for custom views.
#pragma once
#include "Theme.h"

namespace Dana {

enum class Align { Leading, Center, Trailing };

class DANA_API Image {
public:
    Image();
    ~Image();
    Image(const Image&);
    Image& operator=(const Image&);
    static Image load(const std::string& path, int maxWidth = 0, int maxHeight = 0);
    /// Raw 32-bit premultiplied ARGB pixels in native byte order.
    static Image fromPixels(int w, int h, int stride, const uint8_t* argb);
    bool save(const std::string& path) const; ///< PNG or JPEG, by extension
    bool valid() const;
    int width() const;
    int height() const;
    struct Impl;
    std::shared_ptr<Impl> impl;
};

class DANA_API Painter {
public:
    struct Impl;
    explicit Painter(Impl* i) : d(i) {}
    void fillRect(Rect, Color);
    void fillRoundedRect(Rect, double radius, Color);
    void strokeRoundedRect(Rect, double radius, Color, double width = 1);
    void fillGradient(Rect, double radius, Color top, Color bottom);
    void fillEllipse(Rect, Color);
    void line(Point, Point, Color, double width = 1);
    /// Standard glass: tint, edge and highlight. The blur behind it belongs to the compositor.
    void glass(Rect, double radius);
    void text(Rect, const std::string&, Font, Color, Align = Align::Leading, bool wrap = false);
    Size measure(const std::string&, Font, double wrapWidth = 0) const;
    /// A monochrome DanaKit symbol, e.g. "magnifier", "wifi".
    void symbol(const std::string& name, Rect, Color);
    /// A full-colour icon: "app:delver", "folder", "file", a theme icon name or an absolute path.
    void icon(const std::string& name, Rect);
    void image(const Image&, Rect, double radius = 0, bool cover = false);
    void clip(Rect, double radius = 0);
    void save();
    void restore();
    void opacity(double);
    void translate(double dx, double dy);
    void scale(double);
private:
    Impl* d;
};

/// Size of a string outside a paint call, for layout.
DANA_API Size textSize(const std::string&, Font, double wrapWidth = 0);
/// True when `name` is a known symbol.
DANA_API bool hasSymbol(const std::string& name);

} // namespace Dana
