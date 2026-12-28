// DanaKit — value types, signals and subscriptions. No toolkit types appear here.
#pragma once
#include <algorithm>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#if defined(DANAKIT_BUILD)
#define DANA_API __attribute__((visibility("default")))
#else
#define DANA_API
#endif

namespace Dana {

struct Point { double x = 0, y = 0; };
struct Size { double w = 0, h = 0; };
struct Rect {
    double x = 0, y = 0, w = 0, h = 0;
    bool contains(Point p) const { return p.x >= x && p.y >= y && p.x < x + w && p.y < y + h; }
    Rect inset(double d) const { return {x + d, y + d, w - 2 * d, h - 2 * d}; }
    Rect inset(double dx, double dy) const { return {x + dx, y + dy, w - 2 * dx, h - 2 * dy}; }
    Point center() const { return {x + w / 2, y + h / 2}; }
};
struct Color {
    double r = 0, g = 0, b = 0, a = 1;
    static constexpr Color hex(uint32_t rgb, double alpha = 1) {
        return {((rgb >> 16) & 255) / 255.0, ((rgb >> 8) & 255) / 255.0, (rgb & 255) / 255.0, alpha};
    }
    constexpr Color alpha(double k) const { return {r, g, b, a * k}; }
    Color mix(Color o, double t) const {
        return {r + (o.r - r) * t, g + (o.g - g) * t, b + (o.b - b) * t, a + (o.a - a) * t};
    }
};

/// Owns one signal connection. Destroying it disconnects.
class Subscription {
public:
    Subscription() = default;
    explicit Subscription(std::function<void()> off) : off_(std::move(off)) {}
    Subscription(Subscription&& o) noexcept : off_(std::exchange(o.off_, nullptr)) {}
    Subscription& operator=(Subscription&& o) noexcept {
        if (this != &o) { reset(); off_ = std::exchange(o.off_, nullptr); }
        return *this;
    }
    Subscription(const Subscription&) = delete;
    Subscription& operator=(const Subscription&) = delete;
    ~Subscription() { reset(); }
    void reset() { if (auto f = std::exchange(off_, nullptr)) f(); }
private:
    std::function<void()> off_;
};

/// Single-threaded signal. Slots may disconnect themselves, or destroy the signal, while it is emitting.
template <class... A> class Signal {
    struct Slot { uint64_t id; std::function<void(A...)> fn; };
    struct State { std::vector<Slot> slots; uint64_t next = 1; };
    std::shared_ptr<State> s_ = std::make_shared<State>();
public:
    [[nodiscard]] Subscription subscribe(std::function<void(A...)> fn) {
        const auto id = s_->next++;
        s_->slots.push_back({id, std::move(fn)});
        return Subscription([w = std::weak_ptr<State>(s_), id] {
            if (auto s = w.lock()) std::erase_if(s->slots, [id](const Slot& x) { return x.id == id; });
        });
    }
    /// Connect for the lifetime of the signal.
    void connect(std::function<void(A...)> fn) { s_->slots.push_back({s_->next++, std::move(fn)}); }
    void emit(A... a) const {
        auto keep = s_;
        const auto copy = keep->slots;
        for (const auto& c : copy)
            if (std::any_of(keep->slots.begin(), keep->slots.end(), [&](const Slot& x) { return x.id == c.id; })) c.fn(a...);
    }
};

/// Modifier keys, named by role. On a PC keyboard Command is the Super key and Option is Alt.
enum Modifier : unsigned { NoModifier = 0, Shift = 1, Control = 2, Option = 4, Command = 8 };
DANA_API unsigned heldModifiers(); ///< the Modifier keys that are down right now

} // namespace Dana
