#pragma once

#include "formation.hpp"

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
constexpr float cutEnd = .78f;
constexpr float ultimateRelease = cutEnd + .24f;
constexpr float ultimateImpact = ultimateRelease + .44f;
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

// Both position and facing switch only during the fully invisible intervals.
struct ShadowStep {
    bool behind;
    float opacity;
    float lunge;
};

constexpr ShadowStep shadowStep(float age) {
    const bool behind = age >= -.235f && age < .245f;
    const float opacity = behind
        ? ease(phase(age,-.205f,-.085f)) * (1-ease(phase(age,.115f,.22f)))
        : 1-ease(phase(age,-contact,-.265f)) + ease(phase(age,.27f,.41f));
    return {behind,opacity,ease(phase(age,-.115f,0))};
}

struct CastMotion {
    float tilt; // Degrees toward the casting side
    float lift; // Fraction of sprite height
};

constexpr CastMotion castMotion(float time, float start = charge, float fire = release) {
    const float gather = ease(phase(time, start, fire - .12f));
    const float thrust = ease(phase(time, fire - .12f, fire));
    const float settle = ease(phase(time, fire, fire + (recovered-release)));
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
    bool enemyCaster = false;
    int targetSlot = 0;
};

using Teams = std::array<adventure::Formation, 2>;

struct Playback {
    enum Mode { idle, exchange, single, tour, melee, rain, ultimate, lethal };
    Mode mode = idle;
    Exchange clock{};
    Shot shot{};
    std::array<Shot, 2*adventure::Formation::capacity> queue{};
    int step = 0, count = 0;

    float castStart() const { return mode == ultimate ? 0 : charge; }
    float fireTime() const { return mode == ultimate ? ultimateRelease : release; }
    float hitTime() const { return mode == ultimate ? ultimateImpact : impact; }
    bool casting() const {
        return usesMagic() && clock.time >= castStart() && clock.time < fireTime() + (recovered-release);
    }
    float duration() const {
        if (mode == melee) return contact + numberLifetime;
        if (mode == ultimate) return ultimateImpact + 1.65f;
        return finish;
    }
    bool playing() const { return mode != idle && clock.time < duration(); }
    bool usesBlade() const { return mode == exchange || mode == melee; }
    bool usesMagic() const { return mode != idle && mode != melee; }
    bool area() const { return mode == rain || mode == ultimate; }
    int width() const { return mode == rain ? 3 : mode == ultimate ? 5 : 1; }
    int damage() const { return mode == rain ? 152 : mode == ultimate ? 318 : frostDamage; }
    float cost() const { return mode == rain ? .18f : mode == ultimate ? .40f : .15f; }

    void start(Mode action, Shot selection) {
        *this = {};
        mode = action;
        shot = selection;
        if (mode == ultimate) shot.targetSlot = 0;
        if (usesMagic() && !usesBlade() && mode != ultimate) clock.time = charge;
    }

    void startTour(const Teams& teams) {
        *this = {};
        for (bool enemy : {false, true}) {
            const auto& defenders = teams[!enemy];
            if (!teams[enemy].anyAlive()) continue;
            for (int i = 0; i < defenders.size; ++i)
                if (defenders.alive(i)) queue[count++] = {enemy, i};
        }
        if (count) {
            mode = tour;
            shot = queue[0];
            clock.time = charge;
        }
    }

    void advance(float dt, Teams& teams, bool skip = false) {
        if (!playing() || (clock.paused && !skip)) return;
        if (skip) {
            clock = {duration()};
        } else {
            while (mode == tour && step + 1 < count && dt >= finish - clock.time) {
                dt -= finish - clock.time;
                shot = queue[++step];
                clock.time = charge;
            }
            clock.time = std::min(clock.time + dt, duration());
        }
        if (mode == lethal && clock.time >= impact)
            teams[!shot.enemyCaster].fallen[shot.targetSlot] = true;
    }
};
} // namespace demo
