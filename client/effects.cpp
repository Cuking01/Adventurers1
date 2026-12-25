#include "effects.hpp"
#include "exchange.hpp"
#include <raymath.h>
#include <cmath>

namespace demo {
namespace {
constexpr Color ice{87, 229, 255, 255};
constexpr Color blue{37, 110, 224, 255};
constexpr Color gold{255, 190, 63, 255};
constexpr Color ink{45, 25, 56, 255};

Vector2 offset(Vector2 p, float angle, float radius) {
    return {p.x + std::cos(angle)*radius, p.y + std::sin(angle)*radius};
}

void glow(Vector2 p, float radius, Color color, float alpha) {
    DrawCircleGradient(p, radius, Fade(color, alpha), Fade(color, 0));
}

// A faceted shard with a bright edge, also used for the impact sparks.
void shard(Vector2 p, float angle, float length, float width, Color color, float opacity) {
    const auto tip = offset(p, angle, length);
    const auto tail = offset(p, angle, -length*.55f);
    const auto left = offset(p, angle - PI/2, width);
    const auto right = offset(p, angle + PI/2, width);
    DrawTriangle(tail, tip, left, Fade(WHITE, opacity));
    DrawTriangle(tail, right, tip, Fade(color, opacity));
}

void burst(Vector2 p, float age, bool frost) {
    if (age < 0 || age >= .58f) return;
    const float t = age/.58f;
    const float fade = 1-t;
    const Color tint = frost ? ice : gold;
    glow(p, 154*fade, tint, fade);
    glow(p, 78*fade, WHITE, fade);
    if (t < .42f) {
        const float r = 20 + 220*t;
        DrawRing(p, r - 6, r, 0, 360, 64, Fade(WHITE, .85f - t*2));
    }
    for (int i=0; i<22; ++i) {
        const float a = i*2.4f;
        const float speed = 78 + (i*73)%152;
        auto q = offset(p, a, 12 + speed*(1-fade*fade*fade));
        q.y += 108*t*t;
        shard(q, a + (frost ? t*4 : 0), (frost ? 27 : 38)*fade,
              (frost ? 10 : 4)*fade, i%3 ? tint : (frost ? blue : ORANGE), fade);
    }
}
} // namespace

void drawSlash(Vector2 center, float age) {
    if (age < -swingLead || age > .58f) return;
    const float head = phase(age, -swingLead, .065f);
    const float tail = phase(age, .015f, .205f);
    // Tapered crescent, swept from lower left to upper right.
    auto point = [&](float t) {
        return Vector2{center.x + 410*(t-.5f), center.y + 244*(.5f-t) + 56*std::sin(PI*t)-50};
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

void drawTarget(Vector2 feet, float time) {
    const float t = ease(phase(time, charge, release));
    const float r = 116 - 34*t;
    const Color color = Fade(ice, .45f + .5f*t);
    auto point = [&](float a) {
        return Vector2{feet.x + r*std::cos(a), feet.y - 6 + .31f*r*std::sin(a)};
    };
    for (int i = 0; i < 6; ++i) {
        const float base = i*PI/3 + time*1.6f;
        for (int k = 0; k < 10; ++k)
            DrawLineEx(point(base + k*.08f),point(base + (k+1)*.08f),4,color);
        shard(point(base), base, 10, 5, ice, t);
    }
}

void drawIce(const IcePath& path, float time) {
    const auto& [wand, target, lift] = path;
    if (time < charge || time >= impact+.58f) return;
    const float power = ease(phase(time, charge, release));
    const float opacity = 1-phase(time,release,release+.22f);
    if (opacity > 0) {
        const float r = 16+53*power;
        glow(wand, 2*r, blue, opacity);
        glow(wand, r, ice, opacity);
        DrawRing(wand,r-2,r,0,360,64,Fade(ice,opacity));
        for (int i=0;i<6;++i) {
            const float a = i*PI/3 + 2*time;
            auto joint = offset(wand,a,r*.55f);
            DrawLineEx(wand,offset(wand,a,r),4,Fade(WHITE,opacity));
            for (int sign : {-1,1})
                DrawLineEx(joint,offset(joint,a+sign*.85f,r*.31f),3,Fade(WHITE,opacity));
            shard(offset(wand,-a,r*1.28f),-a,11,5,ice,opacity);
        }
    }
    if (time >= release && time < impact) {
        const float flight = phase(time, release, impact);
        const float t = flight * (.65f + .35f*flight);
        const float distance = Vector2Distance(wand, target);
        const float step = std::min(.019f, 14.f/std::max(distance,1.f));
        const auto p = path.at(t);
        for (int i=20;i>0;--i) {
            const float u = t-i*step;
            if (u<0) continue;
            const float f = 1-i/21.f;
            DrawLineEx(path.at(u),path.at(u+step),46*f,Fade(blue,f*.68f));
            DrawLineEx(path.at(u),path.at(u+step),19*f,Fade(ice,f));
            if (i%3==0) shard(offset(path.at(u),i*2.f,30),i,11*f,5*f,ice,f);
        }
        const auto d = Vector2Subtract(p,path.at(t-.01f));
        const float angle = std::atan2(d.y,d.x);
        // The tip reaches the target at impact, even for a short shot.
        const float length = std::min({73.f, distance*.21f, 8.f + distance*t*.6f});
        const auto body = offset(p, angle, -length);
        glow(body, 45 + .7f*length, ice, .9f);
        shard(body, angle, length, length*.33f, blue, 1);
        shard(body, angle, length*.91f, length*.22f, ice, 1);
    }
    burst(target, time-impact, true);
}

void drawDamage(Font font, Vector2 feet, float height, float age, bool frost) {
    if (age < 0 || age >= numberLifetime) return;
    const float alpha = 1-phase(age,.59f,numberLifetime);
    const float pop = 1-phase(age,0,.18f);
    const float size = 61+19*pop;
    const char* label = TextFormat("-%d", frost ? frostDamage : slashDamage);
    const auto width = MeasureTextEx(font,label,size,2).x;
    Vector2 pos{feet.x-width/2, feet.y-height-135-35*ease(phase(age,0,.8f))};
    // Keep numbers above the bars even in the highest slot.
    pos.y = std::max(pos.y, 6.f);
    for (int i=0;i<8;++i)
        DrawTextEx(font,label,offset(pos,i*PI/4,4),size,2,Fade(ink,alpha));
    DrawTextEx(font,label,pos,size,2,Fade(frost ? ice : gold,alpha));
}
} // namespace demo
