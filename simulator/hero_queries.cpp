#include "hero_queries.hpp"
#include "script_log.hpp"
#include "heroes/sunshine_ice.hpp"
#include <adv/protocol.hpp>
#include <algorithm>
#include <bit>

namespace adventure {
namespace {
using vm::Word;
using Data = std::span<Word>;
using S = game::SysStatus;
namespace sys = game::sys;
constexpr Word enemy = Word{1} << 32;
constexpr Word absent = ~Word{0};

Word encode(Side viewer, UnitId id) {
    return (id.side == viewer ? 0 : enemy) | Word(id.slot);
}

const Hero* unit(const ScriptContext& c, Word id) {
    if (id & ~(enemy | 15)) return nullptr;
    auto& t = c.battle.team(id & enemy ? opposite(c.viewer) : c.viewer);
    const int slot = int(id & 15);
    return t.line.contains(slot) ? &t.at(slot) : nullptr;
}

// Keep the wire order independent of the configuration vector, including training units.
struct Mapping {
    unsigned type;
    SkillId slots[5];
};
constexpr Mapping mapping[] = {
    {0x11, {0x1100, 0x1102, 0x1101}},
    {0x12, {0, 0x1202, 0x1201}},
    {heroes::copperId, {heroes::fortitude, heroes::sword, heroes::charge, heroes::taunt, heroes::gale}},
    {heroes::iceId, {heroes::chill, heroes::staff, heroes::bolt, heroes::rain, heroes::ultimate}},
    {heroes::sunshineId, {heroes::ambush, heroes::dagger, heroes::assassinate, heroes::conceal, heroes::hunt}}
};

SkillId nativeSkill(Word id) {
    for (const auto& row : mapping)
        if ((id >> 3) == row.type && (id & 7) < 5) return row.slots[id & 7];
    return 0;
}

Word bits(double value) { return std::bit_cast<Word>(value); }

S write(Data data, std::initializer_list<Word> values) {
    if (data.size() < values.size()) return S::BufferTooSmall;
    std::ranges::copy(values, data.begin());
    return S::Success;
}

S skillCall(ScriptContext& c, unsigned op, const Hero& h, Data data) {
    if (data.size() < 2) return S::BufferTooSmall;
    const Word id = data[1];
    if ((id >> 3) != h.spec.type) return S::TypeMismatch;
    const SkillId native = nativeSkill(id);
    if (!native) return S::InvalidArgument;
    if (!(id & 7))
        return op == sys::rank ? write(data, {Word(h.spec.passiveRank)}) : S::Unsupported;
    const auto& skills = h.spec.skills;
    const auto it = std::ranges::find(skills, native, &Skill::id);
    if (it == skills.end()) return S::InvalidArgument;
    switch (op) {
    case sys::rank: return write(data, {Word(it->rank)});
    case sys::remaining: return write(data, {bits(h.remainingCooldown(native))});
    case sys::lastCast: {
        const auto last = h.lastCast[it - skills.begin()];
        return write(data, {last ? Word(*last) : absent});
    }
    case sys::baseCost: return write(data, {bits(it->ap), bits(it->mp), bits(it->cooldown)});
    case sys::info: return write(data, {Word(it->target), it->basic, bits(it->initialCooldown)});
    }
    if (op == sys::submit || op == sys::propose) {
        if (!c.deciding) return S::InvalidPhase;
        if (op == sys::submit && c.submitted) return S::AlreadySubmitted;
        if (h.id.side != c.viewer) return S::IllegalAction;
    }
    Action a{h.id, native, std::monostate{}};
    if (it->target != Target::none) {
        if (data.size() < 3) return S::BufferTooSmall;
        const Hero* target = unit(c, data[2]);
        if (!target) return S::InvalidUnit;
        if (it->target == Target::tile) a.aim = Tile{target->id.side, target->id.slot};
        else a.aim = target->id;
    }
    // The first three words are actor, skill and aim. Remaining words belong to this skill.
    const auto extra = data.subspan(std::min<std::size_t>(3, data.size()));
    if (!it->accepts(extra)) return S::InvalidArgument;
    a.extra.assign(extra.begin(), extra.end());
    if (op == sys::cost) {
        const auto cost = h.cost(a);
        return write(data, {bits(cost.ap), bits(cost.mp), bits(cost.cooldown)});
    }
    if (op == sys::target) return write(data, {c.battle.canTarget(a)});
    const auto failure = c.battle.failure(a);
    if (op == sys::reason) return write(data, {Word(failure)});
    const bool legal = failure == CastFailure::none;
    if (op == sys::check) return write(data, {legal});
    if (!legal) return S::IllegalAction;
    if (op == sys::propose) c.proposals[h.id.slot] = std::move(a);
    else c.submitted = std::move(a);
    return S::Success;
}

// The payload is self-contained. Even disabled logging validates every field.
S debug(ScriptContext& c, Data data) {
    if (auto status = parseScriptLog(data); status != S::Success) return status;
    const auto pos = data.size();
    if (c.logWords >= pos) {
        c.log.push_back({c.battle.tick(), c.viewer, {data.begin(), data.end()}});
        c.logWords -= pos;
    }
    return S::Success;
}

S dispatch(ScriptContext& c, unsigned op, Data d) {
    const Battle& b = c.battle;
    if (d.empty()) return S::BufferTooSmall;
    switch (op) {
    case sys::tick: return write(d, {Word(b.tick())});
    case sys::limit: return write(d, {Word(b.limit())});
    case sys::first: return write(d, {b.first() != c.viewer});
    case sys::random: return write(d, {c.random()});
    case sys::debug: return debug(c, d);
    case sys::count:
    case sys::roster: {
        if (d[0] > 1) return S::InvalidArgument;
        const auto& team = b.team(d[0] ? opposite(c.viewer) : c.viewer);
        Word n = team.line.size;
        if (op == sys::count) return write(d, {n});
        if (d.size() <= n) return S::BufferTooSmall;
        for (const auto& h : team.units()) d[1 + h.id.slot] = encode(c.viewer, h.id);
        return write(d, {n});
    }
    case sys::valid: return write(d, {b.buff(d[0]) != nullptr});
    case sys::buff: {
        auto* p = b.buff(d[0]);
        if (!p) return S::InvalidHandle;
        return write(d, {Word(p->kind), encode(c.viewer, p->owner), encode(c.viewer, p->source),
                         Word(p->stacks), Word(p->expires), Word(p->sign), Word(p->threshold)});
    }
    }
    const Hero* h = unit(c, d[0]);
    if (!h) return S::InvalidUnit;
    if (op == sys::hasProposal || op == sys::clearProposal || op == sys::commit) {
        if (!c.deciding) return S::InvalidPhase;
        if (h->id.side != c.viewer) return S::IllegalAction;
        auto& slot = c.proposals[h->id.slot];
        if (op == sys::hasProposal) return write(d, {slot.has_value()});
        if (op == sys::clearProposal) {
            slot.reset();
            return S::Success;
        }
        if (c.submitted) return S::AlreadySubmitted;
        if (!slot) return S::NoProposal;
        // Battle state is immutable during decide(). Keep the winning slot editable.
        c.submitted = slot;
        return S::Success;
    }
    const auto& spec = h->spec;
    switch (op) {
    case sys::type: return write(d, {spec.type});
    case sys::alive: return write(d, {b.alive(h->id)});
    case sys::hp: return write(d, {bits(h->hp)});
    case sys::mp: return write(d, {bits(h->mp)});
    case sys::ap: return write(d, {bits(h->ap)});
    case sys::maxHp: return write(d, {bits(spec.maxHp)});
    case sys::maxMp: return write(d, {bits(spec.maxMp)});
    case sys::maxAp: return write(d, {bits(spec.maxAp)});
    case sys::resources:
        return write(d, {bits(h->hp), bits(h->mp), bits(h->ap),
                         bits(spec.maxHp), bits(spec.maxMp), bits(spec.maxAp)});
    case sys::stat:
    case sys::baseStat:
        if (d.size() < 2) return S::BufferTooSmall;
        if (d[1] >= Word(Stat::count)) return S::InvalidArgument;
        return write(d, {bits(op == sys::stat ? h->stat(Stat(d[1])) : spec.stats[d[1]])});
    case sys::stats:
        if (d.size() < Word(Stat::count)) return S::BufferTooSmall;
        for (Word i = 0; i < Word(Stat::count); ++i) d[i] = bits(h->stat(Stat(i)));
        return S::Success;
    case sys::buffCount: return write(d, {h->effects.all().size()});
    case sys::buffs: {
        const auto n = h->effects.all().size();
        if (d.size() <= n) return S::BufferTooSmall;
        std::size_t i = 1;
        for (auto& effect : h->effects.all()) d[i++] = effect.id;
        return write(d, {n});
    }
    case sys::has:
    case sys::find: {
        if (d.size() < 2) return S::BufferTooSmall;
        if (d[1] > 0xffffffffu) return S::InvalidArgument;
        if (op == sys::has) return write(d, {h->effects.has(Kind(d[1]))});
        if (d.size() < 3) return S::BufferTooSmall;
        auto* source = unit(c, d[2]);
        if (!source) return S::InvalidUnit;
        auto* p = h->effects.find(Kind(d[1]), source->id);
        return write(d, {p ? p->id : 0});
    }
    case sys::hero + heroes::sunshineId: {
        auto* hunter = dynamic_cast<const heroes::SunshineIce*>(h);
        if (!hunter) return S::TypeMismatch;
        if (d.size() < 2) return S::BufferTooSmall;
        switch (d[1]) {
        case 0: return write(d, {bits(hunter->potential())});
        case 1: return write(d, {bits(hunter->spendLimit())});
        case 2: return write(d, {bits(hunter->consumedPotential())});
        case 3: return write(d, {hunter->prey() ? encode(c.viewer, *hunter->prey()) : absent});
        default: return S::Unsupported;
        }
    }
    default: return skillCall(c, op, *h, d);
    }
}

template<unsigned Op>
void bindCall(std::vector<vm::SharedCall>& table) {
    table.at(Op) = {
        [](const void* context, std::span<const Word> d) -> Word {
            // Fixed schedule across platforms. See benchmarks/battle_sys_bench.cpp.
            constexpr Word base = 96;
            if constexpr (Op == sys::commit) {
                const auto& c = *static_cast<const ScriptContext*>(context);
                const auto* h = d.empty() ? nullptr : unit(c, d[0]);
                if (!h || h->id.side != c.viewer) return base;
                const auto& slot = c.proposals[h->id.slot];
                return base + (slot ? slot->extra.size() : 0);
            }
            if constexpr (Op == sys::debug)
                return base + d.size() + (d.empty() ? 0 : (std::min<Word>(d[0], d.size()) + 3) / 4);
            if constexpr (Op == sys::buffs || Op == sys::roster)
                return base + (d.size() + 3) / 4;
            if constexpr (Op == sys::stat || Op == sys::stats || Op == sys::has || Op == sys::find ||
                          Op == sys::check || Op == sys::reason || Op == sys::target || Op == sys::cost ||
                          Op == sys::submit || Op == sys::propose) {
                const auto& c = *static_cast<const ScriptContext*>(context);
                const auto* h = d.empty() ? nullptr : unit(c, d[0]);
                const Word n = h ? h->effects.all().size() : 0;
                if constexpr (Op == sys::stats) return base + 3 * n;
                if constexpr (Op == sys::stat) return base + 2 * n;
                return base + 8 + (n + 1) / 2 + (d.size() > 3 ? d.size() - 3 : 0);
            }
            return base;
        },
        [](void* context, Data d) -> Word { return Word(dispatch(*static_cast<ScriptContext*>(context), Op, d)); }
    };
}

template<unsigned Start, std::size_t... I>
void bindRange(std::vector<vm::SharedCall>& table, std::index_sequence<I...>) {
    (bindCall<Start + I>(table), ...);
}
}

std::shared_ptr<const vm::CallTable> battleCalls() {
    static auto calls = [] {
        std::vector<vm::SharedCall> table(sys::hero + heroes::sunshineId + 1);
        bindRange<sys::tick>(table, std::make_index_sequence<7>{});
        bindRange<sys::type>(table, std::make_index_sequence<12>{});
        bindRange<sys::rank>(table, std::make_index_sequence<6>{});
        bindRange<sys::buffCount>(table, std::make_index_sequence<6>{});
        bindRange<sys::target>(table, std::make_index_sequence<8>{});
        bindCall<sys::hero + heroes::sunshineId>(table);
        return std::make_shared<const vm::CallTable>(std::move(table));
    }();
    return calls;
}
}
