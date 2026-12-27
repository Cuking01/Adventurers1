#include "exchange.hpp"
#include <iterator>

using namespace demo;

int main() {
    static_assert(castMotion(charge).tilt == 0 && castMotion(charge).lift == 0);
    static_assert(castMotion(charge + .3f).tilt < 0 && castMotion(charge + .3f).lift > 0);
    static_assert(castMotion(release).tilt > 0);
    static_assert(castMotion(recovered).tilt == 0 && castMotion(recovered).lift == 0);
    static_assert(!shadowStep(-contact).behind && shadowStep(-contact).opacity == 1);
    static_assert(shadowStep(0).behind && shadowStep(0).opacity == 1 && shadowStep(0).lunge == 1);
    static_assert(!shadowStep(.42f).behind && shadowStep(.42f).opacity == 1);
    for (float age : {-.235f, .245f}) {
        if (shadowStep(age-.01f).behind == shadowStep(age+.01f).behind ||
            shadowStep(age-.01f).opacity != 0 || shadowStep(age+.01f).opacity != 0) return 23;
    }
    using enum AttackPose;
    constexpr AttackPose sequence[]{idle, ready, windup, sink, crouch, push, slash, push, windup, ready, idle};
    for (int fps : {30, 60, 144}) {
        int index = 0;
        for (int frame = 0; frame <= fps; ++frame) {
            const Exchange sample{float(frame) / fps};
            if (sample.time <= launch && sample.travel() != 0) return 16;
            if (sample.attackPose() != sequence[index]) {
                if (++index >= std::ssize(sequence) || sample.attackPose() != sequence[index]) return 17;
            }
        }
        if (index + 1 != std::ssize(sequence) || Exchange{contact}.attackPose() != slash) return 18;
    }
    for (int fps : {30, 60, 144}) {
        for (int frame = 0; frame < fps; ++frame) {
            const float time = float(frame) / fps;
            const auto [from, to, fraction] = transition(time);
            if (fraction < 0 || fraction > 1) return 19;
            if (time < launch && from == to) return 20;
            if (time >= contact && time < retreat && (from != slash || to != slash)) return 21;
            if (time >= landed && (from != idle || to != idle)) return 22;
        }
    }
    Exchange e;
    if (e.travel() != 0 || e.striking() || e.casting()) return 1;
    e.advance(contact);
    if (!e.striking() || e.travel() != 1 || e.hpLoss(false) != 0) return 2;
    e.paused = true;
    e.advance(10);
    if (e.time != contact) return 3;
    e.paused = false;
    e.advance((contact + retreat)/2 - e.time);
    if (!e.striking() || e.travel() != 1) return 9;
    e.advance((charge + landed)/2 - e.time);
    if (!e.casting() || e.travel() <= 0 || e.travel() >= 1) return 10;
    e.advance(release - e.time);
    if (e.travel() != 0 || e.striking() || !e.casting() || e.hpLoss(true) != 0) return 4;
    if (e.hpLoss(false) != slashDamage / 1000.f) return 5;
    e.advance(impact - e.time);
    if (e.casting() || e.hpLoss(true) != 0 || e.hpLoss(false) <= 0) return 11;
    e.advance(10);
    if (e.playing() || e.time != finish || e.casting()) return 6;
    if (e.hpLoss(true) != frostDamage / 1000.f) return 7;
    Exchange replay;
    for (int n = 0; n < 300; ++n) replay.advance(1.f / 60);
    if (replay.time != e.time || replay.hpLoss(true) != e.hpLoss(true) ||
        replay.hpLoss(false) != e.hpLoss(false)) return 8;
    Teams teams{};
    Playback shots;
    shots.start(Playback::ultimate, {true,4});
    if (!shots.casting() || shots.shot.targetSlot != 0 || shots.width() != 5) return 24;
    shots.advance(cutEnd,teams);
    if (!shots.casting() || shots.fireTime() <= cutEnd || shots.hitTime() <= shots.fireTime()) return 25;
    shots.advance(shots.hitTime()-cutEnd,teams);
    if (shots.casting() || !shots.playing()) return 26;
    shots.advance(0,teams,true);
    if (shots.playing() || shots.clock.time != shots.duration()) return 27;
    shots.start(Playback::lethal, {false,2});
    shots.advance(impact-charge-.01f, teams);
    if (!teams[1].alive(2)) return 12;
    shots.advance(.02f, teams);
    if (teams[1].alive(2) || teams[1].size != 5) return 13;
    shots.start(Playback::rain, {false,1});
    for (int i=0; i<5; ++i) {
        if (teams[1].covers(1,shots.width(),i) != (i>=1 && i<=3)) return 14;
        if (teams[1].hits(1,shots.width(),i) != (i==1 || i==3)) return 15;
        if (teams[1].hits(4,shots.width(),i) != (i==4)) return 16;
    }
    shots.start(Playback::lethal, {true,4});
    shots.clock.paused = true;
    shots.advance(12,teams);
    if (!teams[0].alive(4)) return 17;
    shots.advance(0,teams,true);
    if (shots.playing() || teams[0].alive(4)) return 18;
    teams[0].resize(-8);
    teams[1].resize(1);
    if (teams[0].size!=1 || teams[1].alive(2)) return 19;
    teams[0].resize(8);
    if (teams[0].size!=5 || !teams[0].alive(4)) return 20;

    // Enumerate both starting sizes and every subset of fallen slots.
    for (int a=1; a<=5; ++a) for (int b=1; b<=5; ++b)
    for (int mask=0; mask<(1<<(a+b)); ++mask) {
        Teams rows{{{a},{b}}};
        int living[2]{};
        for (int i=0; i<a+b; ++i) {
            const int side = i>=a;
            rows[side].fallen[side ? i-a : i] = mask & (1<<i);
            if (!(mask & (1<<i))) ++living[side];
        }
        shots.startTour(rows);
        const int expected = living[0] && living[1] ? living[0]+living[1] : 0;
        if (shots.count != expected) return 21;
        bool seen[2][5]{};
        for (int i=0; i<expected; ++i) {
            const auto [enemy, target] = shots.shot;
            if (!shots.playing() || !shots.clock.casting() || !rows[!enemy].alive(target)
                || seen[enemy][target] || enemy != (i>=living[1])) return 22;
            seen[enemy][target] = true;
            shots.advance(finish-charge,rows);
        }
        if (shots.playing()) return 23;
    }
    return 0;
}
