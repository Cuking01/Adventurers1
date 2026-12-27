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

void drawAmbush(Vector2 home, Vector2 target, float age, bool enemy) {
    constexpr Color violet{183,97,255,255};
    const float dir = enemy ? -1 : 1;
    // Small wisps at either end of the blink, with no trail across the field.
    auto wisps = [&](Vector2 p, float start) {
        const float u = phase(age,start,start+.23f);
        if (u <= 0 || u >= 1) return;
        const float alpha = std::sin(PI*u);
        for (int i=0;i<12;++i) {
            const Vector2 q{p.x+std::cos(2.4f*i)*(34+52*u),p.y-145*u-(i%4)*32};
            shard(q,-PI/2+.3f*dir,8+10*alpha,4,violet,alpha*.68f);
        }
    };
    wisps(home,-.39f);
    wisps(home,.23f);
    wisps({target.x+dir*190,target.y+95},-.25f);
    wisps({target.x+dir*145,target.y+95},.09f);

    const float head = phase(age,-.055f,.049f), tail = phase(age,.015f,.185f);
    if (head <= tail) return;
    const auto point = [&](float u) {
        return Vector2{target.x+dir*345*(.5f-u),target.y+185*(.5f-u)};
    };
    const float k = head-tail;
    auto cut = [&](float width, Color color) {
        const auto a = point(tail), b = point(head), mid = point((tail+head)*.5f);
        const Vector2 left{mid.x-dir*width*k*.47f,mid.y+width*k*.88f};
        const Vector2 right{2*mid.x-left.x,2*mid.y-left.y};
        DrawTriangle(a,b,left,color);
        DrawTriangle(a,right,b,color);
    };
    cut(24,Fade(ink,.8f));
    cut(17,violet);
    cut(8,WHITE);
    if (age >= 0) {
        glow(target,108,violet,k);
        for (int i=0;i<8;++i) {
            const float a = i*PI/4+.24f;
            shard(offset(target,a,age*620),a,54*k,7*k,violet,k);
        }
    }
}
} // namespace demo::effects::sunshine_ice
