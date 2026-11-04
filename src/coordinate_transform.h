#pragma once

#include <cmath>
#include <functional>
#include "Vec2D.h"


// Create transforms that fit a view (grid) into the window while preserving aspect ratio.
// View coordinates are in grid units: x in [0, gridDim.x], y in [0, gridDim.y], y increases upward.
// viewToWindow returns a lambda mapping Vec2D<double> (view) -> Vec2D<int> (window pixels).
// windowToView returns the inverse mapping.
inline auto viewToWindow(const Vec2D<int>& windowDim, const Vec2D<int>& gridDim,
                         double marginLeft = 0.0, double marginRight = 0.0,
                         double marginTop = 0.0, double marginBottom = 0.0) {
    return [windowDim, gridDim, marginLeft, marginRight, marginTop, marginBottom](const Vec2D<double>& viewVec) -> Vec2D<int> {
        double viewW = static_cast<double>(gridDim.x);
        double viewH = static_cast<double>(gridDim.y);
        // Available pixel area after reserving margins
        double availW = static_cast<double>(windowDim.x) - marginLeft - marginRight;
        double availH = static_cast<double>(windowDim.y) - marginTop - marginBottom;
        if (availW <= 0.0) availW = 1.0; // guard
        if (availH <= 0.0) availH = 1.0;
        double pxPerUnit = std::min(availW / viewW, availH / viewH);
        // Center the view inside the available area, then offset by the left/top margins
        double offsetX = marginLeft + (availW - viewW * pxPerUnit) * 0.5;
        double offsetY = marginTop + (availH - viewH * pxPerUnit) * 0.5;
        double winX = offsetX + (viewVec.x) * pxPerUnit;
        // invert y so view y grows upward while window y grows downward
        double winY = offsetY + (viewH - viewVec.y) * pxPerUnit;
        return Vec2D<int>(static_cast<int>(std::round(winX)), static_cast<int>(std::round(winY)));
    };
}

inline auto windowToView(const Vec2D<int>& windowDim, const Vec2D<int>& gridDim,
                         double marginLeft = 0.0, double marginRight = 0.0,
                         double marginTop = 0.0, double marginBottom = 0.0) {
    return [windowDim, gridDim, marginLeft, marginRight, marginTop, marginBottom](const Vec2D<int>& winVec) -> Vec2D<double> {
        double viewW = static_cast<double>(gridDim.x);
        double viewH = static_cast<double>(gridDim.y);
        double availW = static_cast<double>(windowDim.x) - marginLeft - marginRight;
        double availH = static_cast<double>(windowDim.y) - marginTop - marginBottom;
        if (availW <= 0.0) availW = 1.0;
        if (availH <= 0.0) availH = 1.0;
        double pxPerUnit = std::min(availW / viewW, availH / viewH);
        double offsetX = marginLeft + (availW - viewW * pxPerUnit) * 0.5;
        double offsetY = marginTop + (availH - viewH * pxPerUnit) * 0.5;
        double vx = (winVec.x - offsetX) / pxPerUnit;
        double vy = viewH - ((winVec.y - offsetY) / pxPerUnit);
        return Vec2D<double>(vx, vy);
    };
}
