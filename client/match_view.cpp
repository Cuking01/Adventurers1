#include "preview.hpp"
#include "field.hpp"
#include "effects/common.hpp"
#include "effects/copper.hpp"
#include "effects/sunshine_ice.hpp"

namespace {
using namespace demo::field;
using namespace adventure;
using namespace adventure::heroes;
using demo::ease;
using demo::phase;
namespace fx = demo::effects;
namespace frost = demo::effects::ice_stick;
constexpr Color plum{173, 100, 255, 255}, mint{120, 243, 194, 255}, coral{255, 136, 111, 255};
constexpr Color night{27, 26, 51, 232}, ivory{255, 246, 216, 255};

void text(Font font, const char* label, float x, float y, float size, Color tint, bool center = false) {
    if (center) x -= MeasureTextEx(font, label, size, 1).x * .5f;
    DrawTextEx(font, label, {x+1, y+2}, size, 1, fx::ink);
    DrawTextEx(font, label, {x, y}, size, 1, tint);
}

void halo(Vector2 feet, Color tint, float time, float radius) {
    auto point = [&](float a) {
        return Vector2{feet.x + radius*std::cos(a), feet.y - 4 + radius*.31f*std::sin(a)};
    };
    for (int i=0; i<6; ++i) {
        float a = time*2 + i*PI/3;
        for (int k=0; k<10; ++k)
            DrawLineEx(point(a+.08f*k), point(a+.08f*(k+1)), 4, tint);
        DrawPoly(point(a), 4, 7, 0, ivory);
    }
}

void reticle(Vector2 center, float radius, float angle, Color color) {
    for (int i=0; i<4; ++i) {
        const float a = angle+i*PI*.5f;
        DrawRing(center, radius-4, radius, a*RAD2DEG+10, a*RAD2DEG+80, 24, color);
        fx::shard(fx::offset(center, a, radius), a+PI, radius*.37f, radius*.18f, color, 1);
    }
}

void banner(Texture2D texture, bool enemy, float t, Color accent, int rank) {
    const float k = ease(phase(t,0,.16f)) - ease(phase(t,.55f,demo::cutEnd));
    if (k <= 0) return;
    const float dir = enemy ? -1.f : 1.f;
    const float x = (enemy ? 1920 : 0) + dir*(420-750*(1-k));
    DrawRectangleRec({0,286,1920,456}, Fade(night,.87f*k));
    for (int y : {286,742})
        DrawLineEx({0,float(y)}, {1920,float(y)}, 6, Fade(accent,k));
    for (int i=0; i<28; ++i) {
        float sx = std::fmod(i*291.f+1850*t,2400.f)-240;
        Vector2 p{enemy ? 1920-sx : sx, 326.f + (i*67)%405};
        DrawLineEx(p,{p.x+dir*(95+i%7*42),p.y-30},i%4+1,Fade(accent,k*.5f));
    }
    fx::glow({x,500}, 530, accent, .72f*k);
    const float h = 780 + 105*t, w = h*texture.width/texture.height;
    DrawTexturePro(texture, {0,0,enemy ? -float(texture.width) : float(texture.width),float(texture.height)},
                   {x,525,w,h},{w*.5f,h*.5f}, -dir*6,Fade(WHITE,k));
    if (rank == 2)
        for (int i=0; i<36; ++i)
            fx::shard(fx::offset({x,515}, i*2.4f, 300+std::fmod(t*440+i*27,210.f)),
                      i*2.4f, 52, 9, accent, k);
}

void ability(SkillId skill, Vector2 from, Vector2 to, float time, float age) {
    const float lead = phase(age,-.35f,0);
    const float power = lead*(1-phase(age,0,.37f));
    const Color color = skill == hunt || skill == conceal ? plum : fx::gold;
    if (power <= 0) return;
    if (skill == conceal) {
        halo(from,Fade(color,power),time,95+70*lead);
        for (int i=0; i<22; ++i) {
            const float a = i*2.4f + time*3;
            auto p = fx::offset(from, a, 85+(i%5)*9);
            p.y = from.y + (p.y-from.y)*.3f - phase(age,-.24f,.37f)*(160+i%6*40);
            fx::shard(p, -PI/2, 27, 9, color, power);
        }
        fx::glow({from.x,from.y-110},180,color,.6f*power);
    } else if (skill == hunt) {
        reticle(to, 36+175*(1-ease(lead)), 2*time, Fade(plum,power));
        fx::glow(to,100,plum,power);
    }
}

void badges(Font font, const Slot& slot, const demo::Fighter& f, float t) {
    auto p = slot.feet;
    if (f.stun) fx::drawStatus(p,slot.height,.2f+std::fmod(t,1.08f),true);
    if (f.chill) fx::drawStatus(p,slot.height,.4f,false);
    const float y = p.y-slot.height-30;
    const bool taunting = f.taunt && !f.hidden;
    if (taunting) fx::copper::crest({p.x-90,y},25);
    if (f.marked) {
        Vector2 mark{p.x-(taunting ? 142 : 90),y};
        DrawCircleV(mark,24,night);
        reticle(mark,17,t,coral);
    }
    if (taunting || f.broken || f.fortitude || f.potential >= 1) {
        const char* label = taunting ? "嘲讽" : f.broken ? "破甲" :
            f.fortitude ? TextFormat("坚韧 %d",f.fortitude) : TextFormat("潜能 %d",int(f.potential));
        DrawRectangleRounded({p.x-53,p.y+10,106,36},.65f,12,night);
        text(font,label,p.x,p.y+12,30,taunting ? fx::gold : f.broken ? coral : ivory,true);
    }
}

void hud(const demo::Match& match, Font font) {
    const auto& game = match.game();
    if (match.lastAction() && !match.finished()) {
        const auto& action = *match.lastAction();
        const auto& h = game.hero(action.actor);
        const auto& skill = h.spec.skills[h.skillIndex(action.skill)];
        const bool enemy = h.id.side == Side::blue;
        const Color accent = enemy ? coral : mint;
        DrawRectangleRounded({42,42,420,118}, .22f,12,night);
        DrawRectangleRec({42,56,6,90},accent);
        text(font,TextFormat("%s  /  %s",enemy ? "敌方" : "我方",h.spec.name.c_str()),70,52,34,accent);
        text(font,skill.name.c_str(),70,87,52,ivory);
        for (int i=0;i<skill.rank;++i) DrawPoly({431.f-i*24,71},4,10,0,fx::gold);
    }
    DrawRectangleRounded({1412,40,464,137},.22f,16,night);
    text(font,TextFormat("%05.2f",double(match.shownTick())/tickRate),1440,48,46,ivory);
    if (match.paused) text(font,"暂停",1644,55,34,ivory,true);
    const Color accent = match.speed < 1 ? mint : fx::gold;
    text(font,TextFormat("×%.2f",match.speed),1784,52,40,accent,true);
    const float knob = speedStart.x + speedWidth * demo::SpeedScale::position(match.speed);
    DrawLineEx(speedStart,{speedStart.x+speedWidth,speedStart.y},7,{107,108,136,255});
    DrawLineEx(speedStart,{knob,speedStart.y},7,accent);
    constexpr const char* labels[]{"0.25","0.5","1","2","4"};
    for (int i=0; i<5; ++i) {
        const float x = speedStart.x + i*speedWidth/4;
        DrawCircleV({x,speedStart.y},i==2 ? 6 : 4,ivory);
        text(font,labels[i],x,speedStart.y+13,28,ivory,true);
    }
    DrawCircleV({knob,speedStart.y},15,fx::ink);
    DrawCircleV({knob,speedStart.y},12,accent);
    DrawCircleV({knob,speedStart.y},5,ivory);
    DrawRectangleRounded({1185,996,690,56},.6f,12,night);
    text(font,"P 暂停   F 倍速   Enter 跳过   G 重播   0 预览",1530,1004,34,ivory,true);
    if (match.finished()) {
        const auto winner = game.outcome();
        DrawRectangleRec({0,446,1920,188},night);
        for (int y : {446,634}) DrawRectangle(0,y,1920,4,fx::gold);
        text(font,winner == Outcome::draw ? "平局" : winner == Outcome::red ? "我方胜利" : "敌方胜利",
             960,480,108,fx::gold,true);
    }
}
} // namespace

void Preview::drawMatch(Camera2D canvas) const {
    const auto& match = *match_;
    const auto& field = match.field();
    const auto* scene = match.scene() ? &*match.scene() : nullptr;
    const float t = scene ? scene->time : 0, age = scene ? t-scene->impact : -10;
    const SkillId skill = scene ? scene->action.skill : 0;
    const int team = scene ? int(scene->action.actor.side) : 0;
    const int index = scene ? scene->action.actor.slot : 0;
    const int target = scene ? scene->targetSlot() : 0;
    const bool blade = skill == dagger || skill == assassinate;
    const auto shadow = demo::shadowStep(age);
    const bool melee = blade || skill == sword || skill == charge;
    const bool magic = skill == bolt || skill == rain || skill == ultimate || skill == staff;
    const bool area = skill == rain || skill == ultimate || skill == gale;
    const float magicTime = age + (skill == ultimate ? demo::ultimateImpact : demo::impact);
    demo::Teams teams{Formation{3},Formation{3}};
    Board board(teams,0);
    for (int s=0;s<2;++s) for (int i=0;i<3;++i) {
        auto& slot = board.rows[s][i];
        const auto& f = field[s][i];
        slot.hero = f.sprite;
        slot.resources = f.resources;
        slot.alive = f.alive;
        if (!scene) continue;
        const auto& hit = scene->hits[s][i];
        if (hit.lethal && age < .48f) slot.alive = true;
        for (int k=0;k<3;++k) {
            const float before = scene->before[s][i].resources[k];
            const float paid = scene->paid[s][i].resources[k];
            slot.resources[k] = Lerp(before, paid, phase(t,0,.13f))
                + (scene->after[s][i].resources[k]-paid)*ease(phase(age,0,.19f));
        }
    }
    const auto& caster = board.rows[team][index];
    const auto& victim = board.rows[!team][target];
    const float dir = team ? -1 : 1;
    const auto aimPoint = area ? board.center(!team) : victim.feet;
    auto aim = team ? Facing{southwest,false} : face(caster.feet,aimPoint);
    const bool casting = magic && age < -.05f;
    const auto motion = demo::castMotion(magicTime, skill == ultimate ? 0 : demo::charge,
                                        skill == ultimate ? demo::ultimateRelease : demo::release);
    const float sideSign = (aim.direction == southwest) != aim.flip ? -1.f : 1.f;
    const auto emission = demo::castMotion(std::min(magicTime,demo::release));
    const auto tipPose = skill == ultimate ? motion : emission;
    const auto wand = wandTip(caster,aim,tipPose.tilt*sideSign,tipPose.lift);
    const auto path = icePath(wand,victim.chest(),caster,victim,board);
    const float scale = canvas.zoom;
    const auto [dx,dy] = canvas.offset;
    BeginScissorMode(int(dx),int(dy),int(1920*scale),int(1080*scale));
    BeginMode2D(canvas);
    if (scene && (magic || skill == hunt || skill == gale))
        DrawRectangle(0,0,1920,1080,Fade({23,21,68,255},.37f*phase(t,0,.26f)*(1-phase(age,0,.3f))));
    if (skill == assassinate) {
        const float dim = phase(age,-demo::contact,-.21f)*(1-phase(age,-.03f,.16f));
        DrawRectangle(0,0,1920,1080,Fade({31,12,61,255},.32f*dim));
    }
    for (int s=0;s<2;++s) for (int i=0;i<3;++i) {
        const auto& slot = board.rows[s][i];
        const auto& f = field[s][i];
        if (!slot.alive) { fx::drawVacancy(slot.feet); continue; }
        if (skill == assassinate && s == team && i == index) continue;
        if (f.hidden) halo(slot.feet,plum,idleTime_,79);
        if (scene && s == team && i == index) halo(slot.feet,team ? coral : mint,t,112);
        if (magic && s != team && (area || i == target) && age < 0)
            frost::drawTarget(slot.feet,t,phase(age,-.4f,0));
    }
    EndMode2D();

    const auto drawUnit = [&](int s, int i) {
        const auto& slot = board.rows[s][i];
        const auto& f = field[s][i];
        if (!slot.alive) return;
        const bool actor = scene && s == team && i == index;
        const auto hit = scene ? scene->hits[s][i] : demo::Hit{};
        const float fade = hit.lethal ? ease(phase(age,.07f,.48f)) : 0;
        const bool hurt = hit.landed && age >= 0 && age < .28f;
        const bool moving = actor && melee;
        auto facing = s ? Facing{southwest,false} : Facing{side,false};
        if (actor && casting) facing = aim;
        if (moving) facing = {side,bool(team)};
        auto feet = slot.feet;
        const float swing = age + demo::contact;
        float tilt = 0;
        const bool blink = actor && skill == assassinate;
        if (blink && shadow.opacity == 0) return;
        if (blink) {
            if (shadow.behind) {
                facing.flip = !team;
                feet = {victim.feet.x+dir*(185-43*shadow.lunge), victim.feet.y-dir*23};
            }
        } else if (moving && !blade) {
            feet = fx::copper::meleeFeet(feet,victim.chest(),slot.height,age,team,skill == charge);
        } else if (moving) {
            demo::Exchange dash{std::max(0.f,swing)};
            const auto goal = Vector2Add(victim.feet,{-dir*155,dir*22});
            feet = Vector2Lerp(feet,goal,dash.travel());
            feet.y -= std::sin(PI*dash.travel()) * (age > 0 ? 56 : 21);
        } else if (actor && casting) {
            feet.y -= slot.height*motion.lift;
            tilt = sideSign*motion.tilt;
        } else if (actor && skill != gale && skill != taunt) {
            feet.y -= 15*std::sin(PI*phase(age,-.25f,.21f));
        }
        if (hurt) {
            const float recoil = 1-age/.28f;
            feet.x += (skill == assassinate ? -dir : dir)*recoil*(16+7*std::sin(age*105));
            tilt += (skill == assassinate ? -dir : dir)*recoil*8;
        }
        tilt += fade*(s ? 1 : -1)*70;
        const auto pos = GetWorldToScreen2D(feet,canvas);
        const float h = slot.height*scale;
        const bool fromStealth = blink && age < 0 && !shadow.behind && scene->before[s][i].hidden;
        const float opacity = blink ? shadow.opacity*(fromStealth ? .55f : 1.f) : 1-fade;
        const auto tint = blink ? Fade(ColorLerp({54,18,92,255},WHITE,shadow.opacity*shadow.opacity),opacity)
                                : Fade(WHITE,opacity*(f.hidden && !moving ? .55f : 1.f));
        DrawEllipse(int(pos.x),int(pos.y),h*.26f,h*.05f,Fade(fx::ink,.33f*opacity));
        using Action = fx::copper::Action;
        const bool copperAction = actor && (skill == gale || skill == taunt || skill == sword || skill == charge) &&
            fx::copper::drawAction(copperActions_,pos,h,age,team,
                skill == gale ? Action::wind : skill == taunt ? Action::taunt :
                skill == charge ? Action::charge : Action::sword);
        const auto blend = demo::transition(swing);
        if (moving && blade && interpolationAvailable_ && smooth_ && blend.from != blend.to)
            drawTransition(blend,pos,h,tilt,facing.flip,tint);
        else if (!copperAction) {
            const auto pose = moving && blade ? demo::Exchange{swing}.attackPose() : demo::AttackPose::idle;
            const auto& art = pose != demo::AttackPose::idle ? attack_[int(pose)] :
                (actor && casting ? iceCast_ : idle_[slot.hero])[facing.direction];
            auto texture = art.texture;
            const float w = h*art.heightRatio*texture.width/texture.height;
            const float height = h*art.heightRatio*(1+.008f*std::sin(idleTime_*2.8f+i+s));
            const bool flash = hurt && age < .085f;
            if (flash) BeginShaderMode(flash_);
            DrawTexturePro(texture,{0,0,float(facing.flip ? -texture.width : texture.width),float(texture.height)},
                           {pos.x,pos.y,w,height},{w*(facing.flip ? 1-art.anchor : art.anchor),height},tilt,tint);
            if (flash) EndShaderMode();
        }
        if (!moving && !fade)
            drawBars(int(dx+slot.feet.x*scale),int(dy+(slot.feet.y-slot.height-44)*scale),scale,slot,s);
    };
    for (int s : {1,0}) for (int i=0;i<3;++i)
        if (!(melee && s==team && i==index)) drawUnit(s,i);
    if (melee) drawUnit(team,index);

    BeginMode2D(canvas);
    for (int s=0;s<2;++s) for (int i=0;i<3;++i) {
        const auto& slot = board.rows[s][i];
        if (field[s][i].alive && !(melee && s==team && i==index))
            badges(matchFont_,slot,field[s][i],idleTime_);
    }
    if (scene) {
        if (melee) {
            if (skill == assassinate)
                fx::sunshine_ice::drawAmbush(caster.feet,victim.chest(),age,team);
            else if (blade) fx::sunshine_ice::drawSlash(victim.chest(), age, team);
            else fx::copper::cleave(victim.chest(),age,team,skill == charge);
        } else if (magic) {
            const auto& row = board.rows[!team];
            if (skill == ultimate) {
                if (scene->rank == 2 && age < .24f) {
                    for (int i=0; i<24; ++i) {
                        const float cycle = std::fmod(t*1.4f+i*.618f,1.f);
                        const Vector2 p{float((i*617)%1920),1080-1190*cycle};
                        fx::shard(p,-PI/2,28,8,fx::ice,std::sin(PI*cycle)*phase(t,0,.25f)*(1-phase(age,0,.24f)));
                    }
                }
                frost::drawUltimate(row[0].feet,row[2].feet,wand,magicTime,
                                    iceCast_[southwest].texture,icePop_,team);
            } else frost::drawCast(wand,magicTime);
            if (!area) frost::drawIce(path,magicTime);
            else for (int i=0;i<3;++i)
                frost::drawRain(row[i].feet,row[i].height,age,i,scene->hits[!team][i].landed,skill==ultimate);
        } else {
            if (skill == gale)
                fx::copper::gale(caster.feet,caster.height,board.rows[!team][0].chest(),
                                 board.rows[!team][2].chest(),age,team);
            else if (skill == taunt)
                fx::copper::challenge(caster.feet,caster.height,age,team);
            else ability(skill,caster.feet,victim.chest(),t,age);
            if ((skill == gale || skill == hunt) && scene->rank && t < demo::cutEnd)
                banner(idle_[caster.hero][side].texture,team,t,skill==hunt ? plum : fx::gold,scene->rank);
        }
        for (int s=0;s<2;++s) for (int i=0;i<3;++i) {
            const auto& hit = scene->hits[s][i];
            if (!hit.landed) continue;
            const auto& slot = board.rows[s][i];
            if (skill == gale) fx::burst(slot.chest(),age,false);
            if (hit.lethal) fx::drawDefeat(slot.feet,age);
            if (hit.critical && age >= 0 && age < .42f)
                text(matchFont_,"暴击",slot.feet.x+90,slot.feet.y-slot.height-125,38,coral,true);
            fx::drawDamage(damageFont_,slot.feet,slot.height,age*1.85f,magic,int(std::round(hit.lost)));
        }
    }
    hud(match,matchFont_);
    EndMode2D();
    EndScissorMode();
}
