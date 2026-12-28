#pragma once
#include <charconv>
#include <cmath>
#include <optional>
#include <string_view>
namespace Dana {
class Calculator {
    std::string_view s;
    int depth = 0;
    bool valid = true;
    void trim() {
        while (s.starts_with(' ') || s.starts_with('\t'))
            s.remove_prefix(1);
    }
    bool eat(char c) {
        trim();
        if (!s.starts_with(c))
            return false;
        s.remove_prefix(1);
        return true;
    }
    double atom() {
        if (++depth > 32) {
            valid = false;
            return 0;
        }
        double n = 0;
        if (eat('(')) {
            n = expr();
            if (!eat(')'))
                valid = false;
        } else if (eat('-'))
            n = -atom();
        else if (eat('+'))
            n = atom();
        else {
            trim();
            if (s.empty()) {
                valid = false;
                return 0;
            }
            auto r = std::from_chars(s.data(), s.data() + s.size(), n);
            if (r.ec != std::errc{} || !std::isfinite(n))
                valid = false;
            s.remove_prefix(r.ptr - s.data());
        }
        depth--;
        return n;
    }
    double term() {
        double a = atom();
        while (valid) {
            if (eat('*'))
                a *= atom();
            else if (eat('/')) {
                double b = atom();
                if (!b)
                    valid = false;
                else
                    a /= b;
            } else
                break;
        }
        return a;
    }
    double expr() {
        double a = term();
        while (valid) {
            if (eat('+'))
                a += term();
            else if (eat('-'))
                a -= term();
            else
                break;
        }
        return a;
    }

  public:
    static std::optional<double> solve(std::string_view input) {
        if (input.empty() || input.size() > 256)
            return {};
        Calculator c;
        c.s = input;
        double n = c.expr();
        c.trim();
        if (!c.valid || !c.s.empty() || !std::isfinite(n))
            return {};
        return n;
    }
};
} // namespace Dana
