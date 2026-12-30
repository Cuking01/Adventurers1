#pragma once
#include <adv/query.hpp>
#include <vector>

namespace game {
enum class CastFailure : unsigned {
    None, Actor, Skill, Stun, Blind, Silence, Cooldown, Resources, Aim, Special
};
struct Cost { double ap, mp, cooldown; };
struct SkillInfo { unsigned target, basic; double initialCooldown; };

// A proposal is a value. Only cast() submits it to the host.
struct Action {
    unsigned actor, skill, aim;
    std::vector<unsigned> extra{};

private:
    template<class T>
    SysStatus read(unsigned op, T& out) const {
        unsigned data[3] = {actor, skill, aim};
        if (extra.empty()) return detail::read(op, data, 3, out);
        std::vector<unsigned> wire(3 + extra.size());
        for (unsigned i = 0; i < 3; ++i) wire[i] = data[i];
        for (unsigned i = 0; i < extra.size(); ++i) wire[3 + i] = extra[i];
        return detail::read(op, wire.data(), wire.size(), out);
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
    SysStatus cast() const {
        unsigned ignored;
        return read(sys::submit, ignored);
    }
};
struct Skill {
    unsigned actor, id;
    Action action(unsigned aim = none) const { return Action{actor, id, aim}; }
    Action action(unsigned aim, const unsigned* params, unsigned count) const {
        Action a{actor, id, aim};
        a.extra.reserve(count);
        for (unsigned i = 0; i < count; ++i) a.extra.push_back(params[i]);
        return a;
    }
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
