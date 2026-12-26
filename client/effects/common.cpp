#include "common.hpp"
#include "../exchange.hpp"

#include <cmath>

namespace demo::effects {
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

void drawVacancy(Vector2 p) {
    p.y -= 6;
    DrawEllipse(int(p.x),int(p.y),54,17,Fade(ink,.24f));
    DrawEllipseLines(int(p.x),int(p.y),54,17,Fade(WHITE,.65f));
    for (int sign : {-1,1})
        DrawLineEx({p.x-17,p.y-7*sign},{p.x+17,p.y+7*sign},4,Fade(WHITE,.85f));
}

void drawDefeat(Vector2 feet, float age) {
    if (age < .09f || age > .95f) return;
    const float t = phase(age,.09f,.95f);
    for (int i=0; i<24; ++i) {
        Vector2 p{feet.x + 58*std::sin(3.7f*i + t*2),feet.y-15-(105+i%6*28)*t};
        const float a = std::sin(t*PI);
        shard(p,-PI/2,12*a,5*a,i%2 ? gold : WHITE,a);
    }
}

void drawStatus(Vector2 feet, float height, float age, bool stun) {
    const float duration = stun ? 1.5f : .94f;
    if (age < 0 || age >= duration) return;
    const float opacity = 1-phase(age,duration-.2f,duration);
    Vector2 p{feet.x,feet.y-height-(stun ? 70 : 18)};
    if (stun && age < .16f) return;
    if (stun && p.y < 95) p.x -= 144;
    if (stun) {
        DrawEllipseLines(int(p.x),int(p.y),53,7,Fade(gold,opacity));
        for (int i=0; i<3; ++i) {
            const float a = 5*age + i*2*PI/3;
            const Vector2 q{p.x+53*std::cos(a),p.y+7*std::sin(a)};
            DrawPoly(q,5,15,age*90,Fade(ink,opacity));
            for (int j=0; j<5; ++j) {
                const float angle = j*2*PI/5 + age;
                DrawTriangle(offset(q,angle+.75f,6),offset(q,angle,14),
                             offset(q,angle-.75f,6),Fade(gold,opacity));
            }
            DrawPoly(q,5,6,0,Fade(gold,opacity));
        }
    } else {
        // Ice rain applies chill, not a stun. Show a frost badge beside the MP bar.
        Vector2 q{p.x+83,p.y-12};
        DrawCircleV(q,18,Fade(ink,opacity));
        DrawCircleV(q,15,Fade(blue,opacity));
        for (int i=0; i<6; ++i) {
            float a = i*PI/3;
            DrawLineEx(q,offset(q,a,13),3,Fade(WHITE,opacity));
            for (int sign : {-1,1})
                DrawLineEx(offset(q,a,7),offset(offset(q,a,7),a+sign,5),2,Fade(ice,opacity));
        }
    }
}

void drawDamage(Font font, Vector2 feet, float height, float age, bool frost, int damage) {
    if (age < 0 || age >= numberLifetime) return;
    const float alpha = 1-phase(age,.59f,numberLifetime);
    const float pop = 1-phase(age,0,.18f);
    const float size = 61+19*pop;
    const char* label = TextFormat("-%d", damage);
    const auto width = MeasureTextEx(font,label,size,2).x;
    Vector2 pos{feet.x-width/2, feet.y-height-135-35*ease(phase(age,0,.8f))};
    // Keep numbers above the bars even in the highest slot.
    pos.y = std::max(pos.y, 6.f);
    for (int i=0;i<8;++i)
        DrawTextEx(font,label,offset(pos,i*PI/4,4),size,2,Fade(ink,alpha));
    DrawTextEx(font,label,pos,size,2,Fade(frost ? ice : gold,alpha));
}
} // namespace demo::effects
