#pragma once
// raylib-side view of the theme types: Rgb8 -> Color and PaletteT<Rgb8> -> PaletteT<Color>. Only the
// raylib TUs (main / renderer / ui / ui_theme / sound) include this; theme.h itself stays raylib-free.
#include <raylib.h>
#include <cstring>
#include "theme.h"

inline Color rl(Rgb8 c) { return Color{ c.r, c.g, c.b, c.a }; }

using RlPalette = PaletteT<Color>;

// The two instantiations have identical layouts (one 4-byte color per role, alignment 1), so the conversion is a
// straight byte copy. Cheap enough to call once at the top of every draw function.
inline RlPalette toRl(const Palette& p) {
    static_assert(sizeof(Rgb8) == 4 && sizeof(Color) == 4, "Rgb8 must mirror raylib's Color");
    static_assert(sizeof(PaletteT<Rgb8>) == sizeof(PaletteT<Color>), "palette layouts diverged");
    RlPalette out;
    std::memcpy(&out, &p, sizeof out);
    return out;
}
