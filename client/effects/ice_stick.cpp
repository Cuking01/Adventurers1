#include "ice_stick.hpp"
#include "common.hpp"
#include "../exchange.hpp"

#include <raymath.h>
#include <cmath>

namespace demo::effects::ice_stick {
void drawTarget(Vector2 feet, float time, float progress) {
    const float t = ease(progress);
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

void drawCast(Vector2 wand, float time) {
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
}

void drawIce(const IcePath& path, float time) {
    const auto& [wand, target, lift] = path;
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

void drawRain(Vector2 feet, float height, float age, int index, bool occupied, bool ultimate) {
    const Vector2 p{feet.x, feet.y - (occupied ? height*.49f : 5.f)};
    if (!ultimate && age >= -.35f && age < .15f) {
        for (int k=-1; k<=1; ++k) {
            const float t = phase(age,-.32f + .03f*((index+k+3)%3),.055f*std::abs(k));
            if (t <= 0 || t >= 1) continue;
            const float remaining = 1-t*t;
            Vector2 tip{p.x+42*k+98*remaining, p.y-540*remaining+22*std::abs(k)};
            Vector2 tail{tip.x+30,tip.y-165};
            DrawLineEx(tail,tip,14,Fade(ice,.43f));
            glow(tip,62,blue,.66f);
            shard(tip,1.75f,k ? 50 : 74,k ? 14 : 21,blue,1);
            shard(tip,1.75f,k ? 45 : 67,k ? 10 : 15,ice,1);
        }
    }
    if (occupied) burst(p,age,true);
    else if (age >= 0 && age < .32f) {
        const float t = age/.32f;
        DrawEllipseLines(int(p.x),int(p.y),24+54*t,9+17*t,Fade(ice,1-t));
        for (int k=-2; k<=2; ++k)
            shard({p.x+28*k*t,p.y-120*t*(1-t)},k+t,16*(1-t),6*(1-t),ice,1-t);
    }
}

namespace {
// Sample the same spell on the portrait and on the battlefield.
void gatherIce(Vector2 tip, float time, float scale, float opacity) {
    const float power = ease(phase(time,0,ultimateRelease));
    const float flash = phase(time,ultimateRelease,ultimateRelease+.16f);
    opacity *= 1-flash;
    if (opacity <= 0) return;
    const float radius = scale*(24+66*power+58*flash);
    glow(tip,2.15f*radius,blue,opacity);
    glow(tip,1.25f*radius,ice,opacity);
    const float spin = 1.6f*time+power;
    DrawRing(tip,radius-3*scale,radius,0,360,80,Fade(ice,opacity));
    DrawRing(tip,radius*.84f,radius*.86f,0,360,80,Fade(WHITE,opacity*.78f));
    for (int i=0;i<6;++i) {
        const float a = spin + i*PI/3;
        const auto joint = offset(tip,a,radius*.42f);
        DrawLineEx(tip,offset(tip,a,radius*.75f),4*scale,Fade(WHITE,opacity));
        for (int sign : {-1,1})
            DrawLineEx(joint,offset(joint,a+sign*.84f,radius*.24f),3*scale,Fade(WHITE,opacity));
        const float b = i*PI/3-spin;
        DrawRing(tip,radius*1.1f,radius*1.14f,b*RAD2DEG,b*RAD2DEG+46,16,Fade(ice,power*opacity));
        shard(offset(tip,b,radius*1.12f),b,16*scale,7*scale,ice,opacity);
    }
    for (int i=0;i<32;++i) {
        const float t = std::fmod(time*1.6f + i*.277f,1.f);
        const float a = i*2.4f+t*.55f;
        const auto p = offset(tip,a,radius*.32f+scale*175*(1-t));
        const float fade = opacity*std::sin(t*PI);
        DrawLineEx(p,offset(p,a,scale*28*t),scale*2,Fade(ice,fade));
        shard(p,a+PI,scale*9,scale*4,ice,fade);
    }
    glow(tip,radius*(.26f+.4f*power),WHITE,opacity);
}
} // namespace

void drawUltimate(Vector2 first, Vector2 last, Vector2 wand, float time,
                  Texture2D caster, Texture2D pop, bool enemy) {
    // Draw the sigil ahead of the hand so the caster stays readable on small ranks.
    if (time < ultimateRelease+.16f) {
        const float reach = ease(phase(time,0,cutEnd));
        const float opacity = 1-phase(time,ultimateRelease,ultimateRelease+.16f);
        const Vector2 orb{wand.x+(enemy ? -92 : 104)*reach,wand.y+(enemy ? 14 : -48)*reach};
        glow(wand,42,ice,opacity);
        DrawLineEx(wand,orb,5,Fade(ice,opacity*.75f));
        gatherIce(orb,time,.88f,opacity);
    }
    if (time < cutEnd) {
        const float in = ease(phase(time,0,.16f));
        const float out = ease(phase(time,.56f,cutEnd));
        const float alpha = in-out;
        const float dir = enemy ? -1 : 1;
        const float x = (enemy ? 1920 : 0) + dir*(330 - 560*(1-alpha));
        DrawRectangleRec({0,296,1920,440}, Fade({18,32,88,255},.82f*alpha));
        for (int j=0; j<22; ++j) {
            const float y = 300 + (j*139)%428;
            const float sx = std::fmod(j*321.f + time*1850,2400.f)-240;
            DrawLineEx({sx,y},{sx+dir*(190+(j*53)%240),y-25},j%4+1,Fade(ice,.38f*alpha));
        }
        for (int y : {296,736}) DrawLineEx({0,float(y)}, {1920,float(y)},6,Fade(ice,alpha));
        glow({x,510},510,ice,alpha*.75f);
        const float h = 800+time*100;
        const float w = h*caster.width/caster.height;
        DrawTexturePro(caster,{0,0,float(enemy ? caster.width : -caster.width),float(caster.height)},
                       {x,530,w,h},{w*.5f,h*.5f},-dir*6,Fade(WHITE,alpha));
        const auto tip = Vector2Rotate({dir*w*.39f,h*.18f},-dir*6*DEG2RAD);
        gatherIce({x+tip.x,530+tip.y},time,1.65f,alpha);
    }
    const float age = time-ultimateImpact;
    if (time < ultimateRelease || age > .53f) return;
    // Keep both end slots under the ice, including when an end slot is empty.
    const Vector2 center = Vector2Lerp(first,last,.5f);
    const Vector2 axis = Vector2Subtract(last,first);
    const float span = Vector2Length(axis);
    const float angle = span > 0 ? std::atan2(axis.y,axis.x) : .18f;
    const float length = std::max(690.f,span+216);
    // The short wooden handle occupies the final 14% of the cropped texture.
    constexpr float body = .86f;
    const float w = length/body;
    const float h = w*pop.height/pop.width;
    const float fall = phase(time,ultimateRelease,ultimateImpact);
    const float alpha = 1-phase(age,.045f,.26f);
    const float height = center.y+axis.y*.5f+h*.6f;
    const Vector2 hit{center.x,center.y-94};
    const Vector2 pos{hit.x,hit.y-height*(1-fall*fall)};
    if (alpha > 0) {
        const auto left = offset(center,angle,-span*.5f);
        const auto right = offset(center,angle,span*.5f);
        DrawLineEx(offset(left,angle,-76),offset(right,angle,76),65,Fade(ink,.42f*fall*alpha));
        for (int i=0; i<23; ++i) {
            const auto p = offset(pos,angle,length*(i/22.f-.5f));
            glow(p,h*.86f,ice,.22f*alpha);
            const float trail = (80+(i*71)%191)*fall;
            DrawLineEx(p,{p.x,p.y-trail},4+i%4,Fade(WHITE,.52f*alpha));
        }
        // Point the handle toward the inside of the screen for either rank.
        const float pivot = enemy ? body*.5f : 1-body*.5f;
        DrawTexturePro(pop,{0,0,enemy ? float(pop.width) : -float(pop.width),float(pop.height)},
                       {pos.x,pos.y,w,h},{w*pivot,h*.5f},angle*RAD2DEG,Fade(WHITE,alpha));
    }
    if (age >= 0) {
        const float t = ease(phase(age,0,.53f));
        const float opacity = 1-age/.53f;
        const auto rim = [&](float a) {
            const Vector2 p{(length*.45f+144*t)*std::cos(a),(34+168*t)*std::sin(a)};
            return Vector2Add(hit,Vector2Rotate(p,angle));
        };
        auto prev = rim(0);
        for (int i=1; i<=96; ++i) {
            const auto next = rim(i*2*PI/96);
            DrawLineEx(prev,next,10*opacity,Fade(ice,opacity));
            DrawLineEx(prev,next,4*opacity,Fade(WHITE,opacity));
            prev = next;
        }
    }
}
} // namespace demo::effects::ice_stick
