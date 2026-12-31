#pragma once
#include "editor.hpp"
#include <algorithm>
namespace strategy {
using std::to_string;
constexpr Color ink{48, 57, 84, 255}, blue{55, 85, 140, 255}, navy{30, 47, 84, 255}, gold{255, 211, 120, 255},
    cream{255, 248, 228, 255}, paper{255, 254, 247, 255}, muted{126, 107, 89, 255}, rust{162, 80, 40, 255},
    pale{229, 238, 253, 255}, warm{255, 230, 192, 255}, teal{35, 141, 125, 255}, border{212, 188, 147, 255};
inline void box(int x, int y, int w, int h, Color c, int radius = 7) {
    DrawRectangleRounded({float(x), float(y), float(w), float(h)},
                         std::min(1.f, 2.f * radius / std::min(w, h)), 6, c);
}
inline void frame(int x, int y, int w, int h, Color c, Color line, int radius = 7) {
    box(x, y, w, h, line, radius);
    box(x + 1, y + 1, w - 2, h - 2, c, radius);
}
} // namespace strategy
