#pragma once

#include <algorithm>

namespace demo {
// Seconds on a single presentation clock. No combat state is advanced by drawing.
constexpr float launch = .26f;
constexpr float contact = launch + .15f;
constexpr float swingLead = .075f;
constexpr float retreat = contact + .14f;
constexpr float landed = retreat + .33f;
// Start the next windup during the landing, but never fire at a moving target.
constexpr float charge = landed - .10f;
constexpr float release = charge + .50f;
constexpr float recovered = release + .17f;
constexpr float impact = release + .22f;
constexpr float numberLifetime = .96f;
constexpr float finish = impact + numberLifetime;
static_assert(launch < contact - swingLead && contact < retreat && retreat < charge &&
              charge < landed && landed < release && release < impact);
constexpr int slashDamage = 184;
constexpr int frostDamage = 236;

constexpr float phase(float time, float start, float end) {
    return std::clamp((time - start) / (end - start), 0.f, 1.f);
}

constexpr float ease(float t) { return t*t*(3 - 2*t); }

struct CastMotion {
    float tilt; // Degrees toward the casting side
    float lift; // Fraction of sprite height
};

constexpr CastMotion castMotion(float time) {
    const float gather = ease(phase(time, charge, release - .12f));
    const float thrust = ease(phase(time, release - .12f, release));
    const float settle = ease(phase(time, release, recovered));
    const float back = gather - thrust;
    const float forward = thrust - settle;
    return {-3.f*back + 3.5f*forward, .035f*back + .012f*forward};
}

enum class AttackPose { ready, windup, sink, crouch, push, slash, idle };

struct Transition {
    AttackPose from, to;
    float fraction;
};

// Forward and return use the same bidirectional fields. Hold the impact pose.
constexpr Transition transition(float time) {
    using enum AttackPose;
    struct Key { float time; AttackPose pose; };
    constexpr Key keys[] = {
        {0, idle}, {.060f, ready}, {.110f, windup}, {.160f, sink},
        {launch - .035f, crouch}, {launch + .035f, push}, {contact - .035f, slash},
        {retreat, slash}, {retreat + .050f, push}, {retreat + .100f, windup},
        {retreat + .145f, ready}, {retreat + .20f, idle}
    };
    Key prev = keys[0];
    for (auto next : keys) {
        if (time < next.time && next.time > prev.time)
            return {prev.pose, next.pose, phase(time, prev.time, next.time)};
        prev = next;
    }
    return {idle, idle, 0};
}

struct Exchange {
    float time = 0;
    bool paused = false;

    void advance(float dt) {
        if (!paused) time = std::min(time + dt, finish);
    }
    bool playing() const { return time < finish; }
    bool striking() const { return time >= contact - swingLead && time < retreat + .025f; }
    bool casting() const { return time >= charge && time < recovered; }
    AttackPose attackPose() const {
        if (time < .035f) return AttackPose::idle;
        if (time < .085f) return AttackPose::ready;
        if (time < .135f) return AttackPose::windup;
        if (time < .185f) return AttackPose::sink;
        if (time < launch) return AttackPose::crouch;
        if (striking()) return AttackPose::slash;
        if (time < retreat + .075f) return AttackPose::push;
        if (time < retreat + .12f) return AttackPose::windup;
        if (time < retreat + .17f) return AttackPose::ready;
        return AttackPose::idle;
    }
    float travel() const {
        // Accelerate into contact, hold the pose briefly, then ease out of the hop.
        if (time < contact) {
            const float t = phase(time, launch, contact);
            return t*t*(2 - t);
        }
        const float remaining = 1 - phase(time, retreat, landed);
        return remaining*remaining;
    }
    float hpLoss(bool frost) const {
        const float age = time - (frost ? impact : contact);
        return (frost ? frostDamage : slashDamage) / 1000.f * ease(phase(age, 0, .22f));
    }
};

struct Shot {
    bool enemyCaster;
    int targetSlot;
};

struct Playback {
    enum Mode { idle, exchange, single, tour };
    Mode mode = idle;
    Exchange clock{};
    Shot shot{};
    int step = 0;

    bool playing() const { return mode != idle && clock.playing(); }

    void fire(Shot selection) {
        mode = single;
        shot = selection;
        clock = {charge};
    }

    void tourStep(int index) {
        // Follow each defending line from its upper end to its lower end.
        constexpr Shot sequence[]{{false,1}, {false,0}, {false,2},
                                  {true,0}, {true,1}, {true,2}};
        fire(sequence[index]);
        mode = tour;
        step = index;
    }

    void advance(float dt) {
        if (!playing() || clock.paused) return;
        while (mode == tour && step < 5 && dt >= finish - clock.time) {
            dt -= finish - clock.time;
            tourStep(step + 1);
        }
        clock.advance(dt);
    }
};
} // namespace demo
