// DanaKit — desktop surfaces for session components (bars, Dock, overlays, lock and greeter).
#pragma once
#include "Application.h"

namespace Dana {

enum class Layer { Background, Bottom, Top, Overlay };
enum Edge : unsigned { EdgeTop = 1, EdgeBottom = 2, EdgeLeft = 4, EdgeRight = 8 };
enum class Keyboard { None, OnDemand, Exclusive };

struct Screen { std::string name; Rect geometry; double scale = 1; bool primary = false; };
DANA_API std::vector<Screen> screens();
DANA_API Signal<>& screensChanged();

class DANA_API Surface {
public:
    struct Options {
        std::string scope;          ///< namespace seen by the compositor
        std::string screen;         ///< output name; empty = compositor's choice
        Layer layer = Layer::Top;
        unsigned anchors = 0;
        Size size;                  ///< 0 on an axis anchored to both edges
        int reserve = 0;            ///< exclusive zone; -1 ignores other surfaces' zones
        Keyboard keyboard = Keyboard::None;
        double marginLeft = 0, marginTop = 0, marginRight = 0, marginBottom = 0;
        bool lock = false;          ///< a session-lock surface; the other fields are ignored
    };
    static std::shared_ptr<Surface> create(Options, ViewPtr content);
    ~Surface();
    void show();
    void hide();
    bool visible() const;
    void setSize(Size);
    void setReserve(int);
    void setKeyboard(Keyboard);
    /// True once the compositor has given this surface the keyboard.
    bool hasKeyboard() const;
    /// Only these rectangles receive input; clicks elsewhere reach the windows below. Empty list = nothing.
    void setInputRegion(const std::vector<Rect>&);
    void clearInputRegion();
    void onDismiss(std::function<void()>); ///< Escape
    bool snapshot(const std::string& path);
private:
    Surface();
    struct Impl;
    std::unique_ptr<Impl> d;
};

/// Compositor-enforced session lock (ext-session-lock-v1).
class DANA_API SessionLock {
public:
    /// `locked` runs once the compositor confirms; `denied` when another client holds the lock.
    static bool begin(std::function<void()> locked, std::function<void()> denied);
    /// Call only after successful authentication.
    static void unlock();
};

} // namespace Dana
