#include "copper.hpp"
#include "common.hpp"
#include "../exchange.hpp"
#include <raymath.h>
#include <cmath>

namespace demo::effects::copper {
Vector2 meleeFeet(Vector2 start, Vector2 target, float height, float age, bool enemy, bool charge) {
    const float sign = enemy ? -1 : 1;
    // At contact the forward part of the blade crosses the victim's chest.
    const Vector2 stop{target.x-sign*height*.56f, target.y+height*.37f};
    const float brace = ease(phase(age,charge ? -.36f : -.29f,-.18f));
    start.x -= sign*brace*(charge ? 26 : 13)*(1-ease(phase(age,.14f,.42f)));
    const float advance = ease(phase(age,charge ? -.21f : -.17f,-.015f));
    const float back = phase(age,.115f,.46f);
    const float travel = advance*(1-back)*(1-back);
    auto feet = Vector2Lerp(start,stop,travel);
    feet.y -= std::sin(PI*travel)*(age > 0 ? 29 : 7);
    return feet;
}

void cleave(Vector2 target, float age, bool enemy, bool charge) {
    if (age < -.16f || age > .55f) return;
    const float sign = enemy ? -1 : 1;
    // Keep the leading edge at the blade until impact, then carry it through.
    const auto point = [&](float t) {
        return Vector2{target.x + sign*(110*std::sin(t*PI)-106+42*(t-.5f)),
                       target.y + (t-.5f)*245};
    };
    const float head = phase(age,-.05f,.05f), tail = phase(age,.008f,.175f);
    for (int i=0; i<32 && head>tail; ++i) {
        const float t = i/32.f;
        auto a = point(Lerp(tail,head,t)), b = point(Lerp(tail,head,t+1/32.f));
        float width = std::sin(PI*(t+.016f))*(head-tail);
        DrawLineEx(a,b,width*56,Fade(ORANGE,.32f));
        DrawLineEx(a,b,width*32,gold);
        DrawLineEx(a,b,width*15,WHITE);
    }
    if (charge && age < .2f) {
        const float p = phase(age,-.16f,0);
        const float opacity = 1-phase(age,0,.2f);
        for (int i=0; i<7; ++i) {
            Vector2 end{target.x+sign*(p-1)*320, target.y+(i-3)*20.f};
            DrawLineEx({end.x-sign*(240-i*17),end.y+45},end,8,Fade(gold,p*opacity));
        }
        glow(target,125,gold,p*opacity);
    }
    burst(target,age,false);
}

namespace {
// Source pixels, boot midpoint and weapon tip (or hand) in copper-actions.png.
struct Frame { Rectangle source; Vector2 pivot, tip; };
constexpr Frame ready{{38,20,490,584},{311,586},{94,42}};
constexpr Frame slash{{606,80,640,515},{826,563},{1220,386}};
constexpr Frame shout{{68,620,421,628},{335,1230},{409,824}};
constexpr Frame invite{{650,620,480,628},{911,1230},{1081,805}};
constexpr float releaseTime = -.29f;

struct Pose {
    const Frame& frame;
    float step, tilt;
    Vector2 tip(Vector2 feet, float height, float sign) const {
        auto v = Vector2Scale(Vector2Subtract(frame.tip,frame.pivot),height/590);
        v = Vector2Rotate(v,tilt*DEG2RAD);
        return {feet.x+sign*(step*height/256+v.x),feet.y+v.y};
    }
};

Pose windPose(float age) {
    const float brace = ease(phase(age,-.65f,-.42f));
    const float thrust = ease(phase(age,-.41f,releaseTime));
    const float hold = 1-ease(phase(age,-.14f,.21f));
    return {age < -.355f ? ready : slash, (52*thrust-14*brace)*hold,
            (-5*brace+7*thrust)*hold};
}

Pose tauntPose(float age) {
    const float brace = ease(phase(age,-.32f,-.13f));
    const float reach = ease(phase(age,-.12f,.04f));
    const float hold = 1-ease(phase(age,.13f,.38f));
    return {age < -.07f ? shout : invite, (12*reach-5*brace)*hold, (8*reach-5*brace)*hold};
}
}

bool drawAction(Texture2D atlas, Vector2 feet, float height, float age, bool enemy, Action action) {
    const auto sample = [&]() -> Pose {
        switch (action) {
        case Action::wind: return windPose(age);
        case Action::taunt: return tauntPose(age);
        default:
            // Change silhouette during the dash, then follow through and withdraw.
            if (age < -.067f)
                return {ready,0,-5*ease(phase(age,-.29f,-.18f))+10*ease(phase(age,-.18f,-.067f))};
            return {slash,0,-10+13*ease(phase(age,-.067f,.045f))-7*ease(phase(age,.09f,.22f))};
        }
    };
    switch (action) {
    case Action::wind: if (age < -.65f || age > .21f) return false; break;
    case Action::taunt: if (age < -.32f || age > .38f) return false; break;
    case Action::sword: if (age < -.29f || age > .215f) return false; break;
    case Action::charge: if (age < -.36f || age > .215f) return false; break;
    }
    const auto pose = sample();
    auto src = pose.frame.source;
    const float scale = height/590, sign = enemy ? -1 : 1;
    const float x = pose.frame.pivot.x-src.x;
    const Vector2 pivot{(enemy ? src.width-x : x)*scale,(pose.frame.pivot.y-src.y)*scale};
    const Rectangle dest{feet.x+sign*pose.step*height/256,feet.y,src.width*scale,src.height*scale};
    src.width *= sign;
    DrawTexturePro(atlas,src,dest,pivot,sign*pose.tilt,WHITE);
    return true;
}

void gale(Vector2 feet, float height, Vector2 first, Vector2 last, float age, bool enemy) {
    if (age < -.65f || age >= .47f) return;
    const float sign = enemy ? -1 : 1;
    const auto from = windPose(releaseTime).tip(feet,height,sign);
    if (age < -.41f) {
        const auto tip = windPose(age).tip(feet,height,sign);
        const float k = phase(age,-.65f,-.41f);
        glow(tip,70,gold,k);
        for (int i=0;i<4;++i) shard(tip,i*PI/2+age*3,40*k,5,gold,k);
        return;
    }
    if (age < -.14f) {
        const auto start = windPose(-.41f).tip(feet,height,sign);
        auto point = [&](float u) {
            auto p = Vector2Lerp(start,from,u);
            p.x += sign*90*std::sin(PI*u);
            p.y -= 77*std::sin(PI*u);
            return p;
        };
        const float head = phase(age,-.41f,releaseTime), tail = phase(age,-.32f,-.14f);
        // Join the two edges of the stroke continuously, including on the mirrored side.
        auto ribbon = [&](float width, Color tint) {
            Vector2 strip[74];
            for (int i=0;i<=36;++i) {
                const float u = Lerp(tail,head,i/36.f);
                const auto tangent = Vector2Subtract(point(u+.001f),point(u-.001f));
                const auto normal = Vector2Normalize({-tangent.y,tangent.x});
                const auto edge = Vector2Scale(normal,sign*width*(head-tail)*std::sin(PI*i/36));
                strip[2*i] = Vector2Subtract(point(u),edge);
                strip[2*i+1] = Vector2Add(point(u),edge);
            }
            DrawTriangleStrip(strip,74,tint);
        };
        ribbon(21,gold);
        ribbon(11,WHITE);
        glow(point(head),92,gold,head-tail);
    }
    if (age < releaseTime) return;
    const float travel = phase(age,releaseTime,0), fade = 1-phase(age,.06f,.47f);
    const auto center = Vector2Lerp(from,Vector2Lerp(first,last,.5f),travel);
    const auto half = Vector2Scale(Vector2Subtract(last,first),.5f*travel);
    const auto axis = Vector2Normalize(Vector2Subtract(last,first));
    const auto normal = Vector2{-axis.y,axis.x};
    glow(center,220,gold,fade*.75f);
    for (int j=0; j<4; ++j) {
        const auto point = [&](float t) {
            const float angle = t*PI*2+age*17+j*PI*.5f;
            const auto wave = Vector2Scale(normal,(38+54*travel)*std::sin(angle));
            return Vector2Add(center,Vector2Add(Vector2Scale(half,t*2-1),wave));
        };
        for (int i=0;i<48;++i) {
            const float t = i/48.f;
            const float width = 2+17*std::sin(PI*t);
            DrawLineEx(point(t),point(t+1/48.f),width,Fade(j%2 ? gold : WHITE,travel*fade));
        }
    }
}

void crest(Vector2 center, float size) {
    constexpr Vector2 points[]{{0,-.95f},{.87f,-.66f},{.74f,.32f},{0,1.06f},{-.74f,.32f},{-.87f,-.66f}};
    auto shield = [&](float r, Color c) {
        for (int i=0;i<6;++i)
            DrawTriangle(center,Vector2Add(center,Vector2Scale(points[(i+1)%6],r)),
                         Vector2Add(center,Vector2Scale(points[i],r)),c);
    };
    shield(size,ink);
    shield(.89f*size,gold);
    shield(.72f*size,{13,82,92,255});
    for (int i=0;i<4;++i) shard(center,i*PI/2,size*.52f,size*.15f,gold,1);
}

void challenge(Vector2 feet, float height, float age, bool enemy) {
    if (age < -.31f || age > .4f) return;
    const float sign = enemy ? -1 : 1;
    const auto hand = tauntPose(age).tip(feet,height,sign);
    const float k = phase(age,-.31f,-.08f)*(1-phase(age,.02f,.32f));
    glow(hand,85,gold,k);
    if (age < -.07f) return;
    const float wave = ease(phase(age,-.07f,.36f));
    for (int i=-2;i<=2;++i) {
        const float a = (enemy ? PI : 0)+sign*i*.45f;
        shard(offset(hand,a,35+100*wave),a,i%2 ? 35 : 56,10,gold,k);
    }
    const float radius = 35+160*wave;
    DrawRing(hand,radius-7,radius,enemy ? 125 : -55,enemy ? 235 : 55,32,Fade(gold,k));
}
}
