#include "legacy.hpp"

namespace adventure::legacy {
using namespace heroes;

SkillPoints build(std::string_view ranks) {
    SkillPoints points;
    if (ranks.size() != SkillPoints::count) throw std::invalid_argument("加点需要五位数字");
    for (std::size_t i = 0; i < ranks.size(); ++i) {
        if (ranks[i] < '0' || ranks[i] > '2') throw std::invalid_argument("单技能最多两点");
        for (int j = 0; j < ranks[i] - '0'; ++j)
            if (!points.invest(i)) throw std::invalid_argument("加点总数超过三点");
    }
    return points;
}

namespace {
struct Targets {
    Tile start;
    int alive = 0, hits = 0;
    std::optional<UnitId> weakest;
};

Targets findTargets(const Battle& b, UnitId actor) {
    Side enemy = opposite(actor.side);
    Targets result{{enemy, 0}, 0, 0, {}};
    const auto& team = b.team(enemy);
    for (const auto& h : team.units) {
        int hits = 0;
        for (int i = h.id.slot; i < h.id.slot + 3; ++i) hits += team.line.alive(i);
        if (hits > result.hits) {
            result.start.slot = h.id.slot;
            result.hits = hits;
        }
        if (!b.alive(h.id)) continue;
        ++result.alive;
        if (b.canTarget(actor, h.id) && (!result.weakest || h.hp < b.hero(*result.weakest).hp))
            result.weakest = h.id;
    }
    return result;
}

} // namespace

std::optional<Action> choose(const Battle& b, Side side, bool conditionalReserve) {
    const auto& units = b.team(side).units;
    auto actor = std::ranges::find_if(units, [&](const Hero& h) { return b.alive(h.id); });
    if (actor == units.end()) return {};
    const auto targets = findTargets(b, actor->id);
    const bool warrior = actor->spec.type == copperId;
    auto legal = [&](const Action& a) { return b.rejection(side, a).empty(); };

    if (warrior) {
        bool protectedNow = false;
        for (const auto& h : units) {
            if (!b.alive(h.id)) continue;
            if (h.effects.has(Kind::taunt)) {
                protectedNow |= !h.effects.has(Kind::stealth);
                continue;
            }
            auto start = h.lastCast[h.skillIndex(taunt)];
            auto spent = h.lastCast[h.skillIndex(gale)];
            Action cast{h.id, gale, targets.start};
            if (start && b.tick() - *start <= 5 * tickRate && (!spent || *spent < *start) && legal(cast))
                return cast;
        }
        if (!protectedNow) {
            std::optional<Action> best;
            for (const auto& h : units) {
                Action cast{h.id, taunt, std::monostate{}};
                if (legal(cast) && (!best || h.hp > b.hero(best->actor).hp)) best = cast;
            }
            if (best) return best;
        }
    } else if (targets.alive >= 3) {
        bool spaced = true;
        for (const auto& h : units)
            if (auto time = h.lastCast[h.skillIndex(ultimate)]; time && b.tick() - *time < 32) spaced = false;
        if (spaced) {
            for (const auto& h : units) {
                Action cast{h.id, ultimate, std::monostate{}};
                if (legal(cast)) return cast;
            }
        }
    }

    // Preserve the old script's AP reserve even when fewer than three enemies remain.
    auto reserve = [&](const Hero& h, double threshold) {
        if (h.spec.type != iceId) return false;
        auto index = h.skillIndex(ultimate);
        if (conditionalReserve && (targets.alive < 3 || h.mp + epsilon < h.spec.skills[index].mp))
            return false;
        return h.readyAt[index] <= b.tick() && h.ap < threshold;
    };
    if (!warrior && targets.hits >= 2)
        for (const auto& h : units) {
            Action cast{h.id, rain, targets.start};
            if (!reserve(h, 135) && legal(cast)) return cast;
        }
    if (!targets.weakest) return {};
    for (const auto& h : units) {
        Action cast{h.id, warrior ? charge : bolt, *targets.weakest};
        if (!reserve(h, 130) && legal(cast)) return cast;
    }
    for (const auto& h : units) {
        Action cast{h.id, warrior ? sword : staff, *targets.weakest};
        if (h.ap + 10 > h.spec.maxAp && legal(cast)) return cast;
    }
    return {};
}
} // namespace adventure::legacy
