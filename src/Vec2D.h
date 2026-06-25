#pragma once

#include <cmath>

#ifndef PI
#define PI 3.14159265358979323846
#endif


template <class T>
class Vec2D {
public:
	T x, y;
	
	Vec2D() :x(0), y(0) {}
	Vec2D(T x, T y) : x(x), y(y) {}
	Vec2D(const Vec2D& v) : x(v.x), y(v.y) {}
	
	Vec2D& operator=(const Vec2D& v) {
		x = v.x;
		y = v.y;
		return *this;
	}
	
	Vec2D operator+(const Vec2D& v) const {
		return Vec2D(x + v.x, y + v.y);
	}
	Vec2D operator-(const Vec2D& v) const {
		return Vec2D(x - v.x, y - v.y);
	}
    
	Vec2D& operator+=(const Vec2D& v) {
		x += v.x;
		y += v.y;
		return *this;
	}
	Vec2D& operator-=(const Vec2D& v) {
		x -= v.x;
		y -= v.y;
		return *this;
	}
	
	Vec2D operator+(double s) {
		return Vec2D(x + s, y + s);
	}
	Vec2D operator-(double s) {
		return Vec2D(x - s, y - s);
	}
	Vec2D operator*(double s) {
		return Vec2D(x * s, y * s);
	}
	Vec2D operator/(double s) {
		return Vec2D(x / s, y / s);
	}
	
	
	Vec2D& operator+=(double s) {
		x += s;
		y += s;
		return *this;
	}
	Vec2D& operator-=(double s) {
		x -= s;
		y -= s;
		return *this;
	}
	Vec2D& operator*=(double s) {
		x *= s;
		y *= s;
		return *this;
	}
	Vec2D& operator/=(double s) {
		x /= s;
		y /= s;
		return *this;
	}
	
	void set(T x, T y) {
		this->x = x;
		this->y = y;
	}
	
	void rotate(double deg) {
		double theta = deg / 180.0 * PI;
		double c = cos(theta);
		double s = sin(theta);
		double tx = x * c - y * s;
		double ty = x * s + y * c;
		x = tx;
		y = ty;
	}
	
	Vec2D& normalize() {
		double len = length();
		if (len == 0.0) return *this;
		*this *= (1.0 / len);
		return *this;
	}

	double dist(const Vec2D& v) const {
		Vec2D d(v.x - x, v.y - y);
		return d.length();
	}
	double length() const {
		return std::sqrt(x * x + y * y);
	}
	void truncate(double length) {
		double angle = atan2f(y, x);
		x = length * cos(angle);
		y = length * sin(angle);
	}
	
	Vec2D ortho() const {
		return Vec2D(y, -x);
	}
	
	static double dot(const Vec2D& v1, const Vec2D& v2) {
		return v1.x * v2.x + v1.y * v2.y;
	}
	static double cross(const Vec2D& v1, const Vec2D& v2) {
		return (v1.x * v2.y) - (v1.y * v2.x);
	}
	
};

typedef Vec2D<float> vec2f;
typedef Vec2D<double> vec2d;