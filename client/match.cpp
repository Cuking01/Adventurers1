#include "match.hpp"
#include "heroes/sunshine_ice.hpp"

namespace demo {
using namespace adventure;
using namespace adventure::heroes;

int Scene::targetSlot() const {
    if (auto target = std::get_if<UnitId>(&action.aim)) return target->slot;
    if (auto tile = std::get_if<Tile>(&action.aim)) return tile->slot;
    return 1;
}

float Scene::windup() const {
    switch (action.skill) {
    case ultimate: return rank ? ultimateImpact : ultimateImpact - cutEnd;
    case bolt: case rain: return demo::impact - demo::charge;
    case staff: return .38f;
    case dagger: case assassinate: return contact;
    case sword: return .32f;
    case heroes::charge: return .39f;
    case taunt: return .34f;
    case gale: return rank ? cutEnd + .55f : .68f;
    case hunt: return rank ? cutEnd + .34f : .44f;
    default: return .27f;
    }
}

Field Match::capture() const {
    Field field{};
    for (auto side : {Side::red, Side::blue}) {
        for (const auto& h : game_.team(side).units()) {
            auto& f = field[int(side)][h.id.slot];
            f.sprite = h.spec.type == copperId ? 0 : h.spec.type == iceId ? 1 : 2;
            f.alive = game_.alive(h.id);
            f.resources = {float(h.hp / h.spec.maxHp), float(h.mp / h.spec.maxMp), float(h.ap / h.spec.maxAp)};
            for (const auto& buff : h.effects.all()) {
                switch (buff.kind) {
                case Kind::stealth: f.hidden = true; break;
                case Kind::taunt: f.taunt = true; break;
                case Kind::stun: f.stun = true; break;
                case Kind::armorBreak: f.broken = true; break;
                case Kind::chill: f.chill += buff.stacks; break;
                case Kind::fortitude: f.fortitude += buff.stacks; break;
                default: break;
                }
            }
            if (f.alive && h.spec.type == sunshineId) {
                const auto& hunter = static_cast<const SunshineIce&>(h);
                f.potential = hunter.potential();
                if (auto prey = hunter.prey()) field[int(prey->side)][prey->slot].marked = true;
            }
        }
    }
    return field;
}

Match::Match(const mixed::Lineup& lineup, unsigned seed)
    : game_(lineup.red, lineup.blue, {.seed = seed, .record = false}) {
    for (auto side : {Side::red, Side::blue}) {
        for (int i = 0; i < 3; ++i) {
            auto& h = game_.hero({side, i});
            h.usedSkill.add([this](const CastEvent&) { scene_->paid = capture(); }, priority::intercept);
            h.damaged.add([this](const DamageResult& result) {
                if (!scene_) return;
                const auto target = result.damage.target;
                auto& hit = scene_->hits[int(target.side)][target.slot];
                hit.landed = true;
                hit.critical |= result.critical;
                hit.lethal |= result.lethal;
                hit.lost += result.lost;
            });
        }
    }
    field_ = capture();
}

void Match::step() {
    shownTick_ = game_.tick();
    game_.step([this](const Battle& b, Side side) {
        auto action = mixed::choose(b, side);
        if (action) {
            auto& s = scene_.emplace();
            s.action = *action;
            lastAction_ = *action;
            const auto& h = b.hero(action->actor);
            s.rank = h.spec.skills[h.skillIndex(action->skill)].rank;
            s.before = capture();
            s.impact = s.windup();
        }
        return action;
    });
    field_ = capture();
    if (scene_) {
        auto& s = *scene_;
        s.after = field_;
        float tail = .52f;
        for (const auto& row : s.hits)
            for (const auto& hit : row) if (hit.lethal) tail = .95f;
        s.duration = s.impact + tail;
    }
    wait_ = 1.f / tickRate;
}

void Match::advance(float dt) {
    if (paused) return;
    float budget = dt * speed;
    while (budget > 0 && !finished()) {
        if (scene_) {
            auto& s = *scene_;
            const float left = s.duration - s.time;
            if (budget < left) { s.time += budget; return; }
            budget -= left;
            scene_.reset();
        } else if (wait_ > budget) {
            wait_ -= budget;
            return;
        } else {
            budget -= wait_;
            step();
        }
    }
}

void Match::skipAction() {
    if (scene_) scene_.reset();
    else {
        while (!finished() && !scene_) step();
        scene_.reset();
    }
}

void Match::finish() {
    scene_.reset();
    while (!finished()) { step(); scene_.reset(); }
}
} // namespace demo
