#pragma once
#include <adv/query.hpp>

namespace game {
enum class CastFailure : unsigned {
    None, Actor, Skill, Stun, Blind, Silence, Cooldown, Resources, Aim, Special
};
struct Cost { double ap, mp, cooldown; };
struct SkillInfo { unsigned target, basic; double initialCooldown; };

// A local action borrows optional scratch storage only until the SYS returns.
struct Action {
    unsigned actor, skill, aim;
    unsigned* buffer = nullptr;
    unsigned cells = 3;

private:
    template<class T>
    SysStatus read(unsigned op, T& out) const {
        if (cells < 3) return SysStatus::BufferTooSmall;
        unsigned data[3] = {actor, skill, aim};
        if (!buffer) {
            if (cells != 3) return SysStatus::InvalidArgument;
            return detail::read(op, data, 3, out);
        }
        for (unsigned i = 0; i < 3; ++i) buffer[i] = data[i];
        return detail::read(op, buffer, cells, out);
    }
    template<class T>
    Result<T> query(unsigned op) const {
        T value{};
        auto status = read(op, value);
        if (status != SysStatus::Success) return std::unexpected<SysStatus>(status);
        return value;
    }
public:
    Result<unsigned> canTarget() const { return query<unsigned>(sys::target); }
    Result<unsigned> canCast() const { return query<unsigned>(sys::check); }
    Result<CastFailure> reason() const { return query<CastFailure>(sys::reason); }
    Result<Cost> cost() const { return query<Cost>(sys::cost); }
    SysStatus getcanTarget(unsigned& out) const { return read(sys::target, out); }
    SysStatus getcanCast(unsigned& out) const { return read(sys::check, out); }
    SysStatus getreason(CastFailure& out) const { return read(sys::reason, out); }
    SysStatus getcost(Cost& out) const { return read(sys::cost, out); }
    SysStatus propose() const {
        unsigned ignored;
        return read(sys::propose, ignored);
    }
    SysStatus cast() const {
        unsigned ignored;
        return read(sys::submit, ignored);
    }
};
struct Skill {
    unsigned actor, id;
    Action action(unsigned aim = none) const { return Action{actor, id, aim}; }
    // Reserve wire[0..2] for the header and query results, then append skill parameters.
    Action withParams(unsigned aim, unsigned* wire, unsigned cells) const {
        return Action{actor, id, aim, wire, cells};
    }
    SysStatus propose(unsigned aim = none) const { return action(aim).propose(); }
    SysStatus cast(unsigned aim = none) const { return action(aim).cast(); }
    Result<unsigned> canTarget(unsigned aim = none) const { return action(aim).canTarget(); }
    Result<unsigned> canCast(unsigned aim = none) const { return action(aim).canCast(); }
    Result<CastFailure> reason(unsigned aim = none) const { return action(aim).reason(); }
    Result<Cost> cost(unsigned aim = none) const { return action(aim).cost(); }
#define ADV_SKILL_QUERY(T, name, n) \
    Result<T> name() const { unsigned data[n] = {actor, id}; return detail::query<T>(sys::name, data, n); } \
    SysStatus get##name(T& out) const { unsigned data[n] = {actor, id}; return detail::read(sys::name, data, n, out); }
    ADV_SKILL_QUERY(unsigned, rank, 2)
    ADV_SKILL_QUERY(double, remaining, 2)
    ADV_SKILL_QUERY(unsigned, lastCast, 2)
    ADV_SKILL_QUERY(Cost, baseCost, 3)
    ADV_SKILL_QUERY(SkillInfo, info, 3)
#undef ADV_SKILL_QUERY
};
}
