#pragma once
// The glow some bodies carry (avatars, some trusts and monsters): the game lays copies of the body's own picture around
// it, shifted in a slowly turning ring, behind the body. It made them for a 1 024 x 768 screen: shifts of a few pixels,
// and the copies taken from a 256 x 256 picture stretched over the screen, which on today's screens leaves no ring to
// see and a blocky edge. Here the shifts are the same share of the screen's height whatever its size, and the picture the
// copies are taken from is the body's own, each copy with a crisp edge. The colours, their strengths and the dark line at
// the body's edge are the game's. Apart from D3D12 so it can be tested offline (tests/body-fade-test.cpp); the drawing is
// glow_pass.cpp.
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace xi12::native {
constexpr double kGlowLines = 768;     // the screen height the game's pixel shifts were made for
constexpr unsigned kGlowCopies = 16;   // the most copies drawn (the game's models have up to 7)
// One copy as the shader reads it: its shift in shares of the view's width and height, and its colour (the game doubles
// the colour and takes its alpha four times).
struct GlowCopy { float shift[2], pad[2], colour[4]; };

// The shift of a copy `pixels` from the body on the game's screen at `angle` (the game's: right by the sine, down by the
// cosine). `x` and `y` are the view's lens (its projection's _11 and _22), `lens` the _22 of the game's own camera: a
// circle on the screen whatever the pixels' shape, and in a headset's eye the same angle as on the flat screen.
inline void glow_shift(double pixels, double angle, float x, float y, float lens, float (&shift)[2]) {
    shift[0] = float(std::sin(angle) * pixels / kGlowLines * x / lens);
    shift[1] = float(std::cos(angle) * pixels / kGlowLines * y / lens);
}
// The size of one of the game's 256 x 256 pictures for a view this size: the proportion 256 x 256 had to 1 024 x 768.
// The glow's solid backing is taken from one; heat haze, water shimmer and spells' distortion copy the world into one.
inline void copy_size(uint32_t width, uint32_t height, uint32_t &w, uint32_t &h) {
    w = (std::max)(256u, width / 4);
    h = (std::max)(256u, height / 3);
}
} // namespace xi12::native
