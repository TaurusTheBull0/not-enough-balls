#pragma once
// 2-D vector math for the simulation and the UI. Header-only, raylib-free.
#include <cmath>

// pi as a double. Deliberately NOT named PI: raylib defines a float `PI` macro, and with one name for
// both, which of them a translation unit sees would depend on its include order.
inline constexpr double NEB_PI = 3.14159265358979323846;

template <class T>
class Vec2D {
public:
    T x, y;

    Vec2D() : x(0), y(0) {}
    Vec2D(T x_, T y_) : x(x_), y(y_) {}

    Vec2D operator+(const Vec2D& v) const { return Vec2D(x + v.x, y + v.y); }
    Vec2D operator-(const Vec2D& v) const { return Vec2D(x - v.x, y - v.y); }
    Vec2D& operator+=(const Vec2D& v) { x += v.x; y += v.y; return *this; }
    Vec2D& operator-=(const Vec2D& v) { x -= v.x; y -= v.y; return *this; }

    // Scalar scaling only. There is deliberately no scalar + / -: broadcasting one number to BOTH
    // components is a footgun.
    Vec2D operator*(double s) const { return Vec2D(x * s, y * s); }
    Vec2D operator/(double s) const { return Vec2D(x / s, y / s); }
    Vec2D& operator*=(double s) { x *= s; y *= s; return *this; }
    Vec2D& operator/=(double s) { x /= s; y /= s; return *this; }

    double length() const { return std::sqrt(x * x + y * y); }

    // In place; a zero vector stays zero.
    Vec2D& normalize() {
        const double len = length();
        if (len == 0.0) return *this;
        *this *= (1.0 / len);
        return *this;
    }

    static double dot(const Vec2D& a, const Vec2D& b)   { return a.x * b.x + a.y * b.y; }
    static double cross(const Vec2D& a, const Vec2D& b) { return a.x * b.y - a.y * b.x; }
};

typedef Vec2D<double> vec2d;
