#include "sunshine_ice.hpp"
#include "common.hpp"
#include "../exchange.hpp"

#include <cmath>

namespace demo::effects::sunshine_ice {
void drawSlash(Vector2 center, float age, bool flip) {
    if (age < -swingLead || age > .58f) return;
    const float head = phase(age, -swingLead, .065f);
    const float tail = phase(age, .015f, .205f);
    // Tapered crescent, swept from lower left to upper right.
    auto point = [&](float t) {
        return Vector2{center.x + (flip ? -410 : 410)*(t-.5f), center.y + 244*(.5f-t) + 56*std::sin(PI*t)-50};
    };
    for (int i=0; i<48 && head>tail; ++i) {
        const float t = tail + (head-tail)*i/48;
        const float w = std::sin(PI*(i+.5f)/48)*(head-tail);
        const auto a = point(t);
        const auto b = point(t + (head-tail)/48);
        DrawLineEx(a,b,66*w,Fade(ORANGE,.36f));
        DrawLineEx(a,b,38*w,gold);
        DrawLineEx(a,b,21*w,WHITE);
    }
    burst(center, age, false);
}
} // namespace demo::effects::sunshine_ice
