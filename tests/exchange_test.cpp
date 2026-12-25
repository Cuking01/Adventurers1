#include "exchange.hpp"
#include <iterator>

using namespace demo;

int main() {
    static_assert(castMotion(charge).tilt == 0 && castMotion(charge).lift == 0);
    static_assert(castMotion(charge + .3f).tilt < 0 && castMotion(charge + .3f).lift > 0);
    static_assert(castMotion(release).tilt > 0);
    static_assert(castMotion(recovered).tilt == 0 && castMotion(recovered).lift == 0);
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
    Playback shots;
    shots.tourStep(0);
    bool seen[2][3]{};
    for (int i=0; i<6; ++i) {
        const auto [enemy, target] = shots.shot;
        if (!shots.playing() || !shots.clock.casting() || seen[enemy][target]) return 12;
        seen[enemy][target] = true;
        shots.advance(finish-charge);
    }
    if (shots.playing()) return 13;
    shots.tourStep(0);
    shots.clock.paused = true;
    shots.advance(12);
    if (shots.step != 0 || shots.clock.time != charge) return 14;
    shots.fire({true, 2});
    shots.advance(12);
    if (shots.playing() || shots.clock.hpLoss(true) != frostDamage/1000.f) return 15;
    return 0;
}
