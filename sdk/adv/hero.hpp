#pragma once
#include <adv/buff.hpp>
#include <adv/skill.hpp>

namespace game {
enum class Stat : unsigned { Attack, Armor, MagicResist, Agility, HpRegen, MpRegen };
struct Resources { double hp, mp, ap, maxHp, maxMp, maxAp; };
struct Stats { double attack, armor, magicResist, agility, hpRegen, mpRegen; };

class Hero {
    unsigned id_;
public:
    explicit Hero(UnitId id) : id_(id.raw()) {}
    explicit Hero(unsigned id) : id_(id) {}
    unsigned id() const { return id_; }
    bool hasProposal() const { return detail::one<unsigned>(sys::hasProposal, id_).value_or(0) != 0; }
    SysStatus clearProposal() const {
        unsigned unit = id_;
        return static_cast<SysStatus>(__builtin_sys(sys::clearProposal, &unit, 1));
    }
    SysStatus commit() const {
        unsigned unit = id_;
        return static_cast<SysStatus>(__builtin_sys(sys::commit, &unit, 1));
    }
    Skill skill(unsigned skillId) const { return Skill{id_, skillId}; }

#define ADV_HERO_QUERY(T, name) \
    Result<T> name() const { unsigned data[sizeof(T)] = {id_}; return detail::query<T>(sys::name, data, sizeof(T)); } \
    SysStatus get##name(T& out) const { unsigned data[sizeof(T)] = {id_}; return detail::read(sys::name, data, sizeof(T), out); }
    ADV_HERO_QUERY(unsigned, type)
    ADV_HERO_QUERY(unsigned, alive)
    ADV_HERO_QUERY(double, hp)
    ADV_HERO_QUERY(double, mp)
    ADV_HERO_QUERY(double, ap)
    ADV_HERO_QUERY(double, maxHp)
    ADV_HERO_QUERY(double, maxMp)
    ADV_HERO_QUERY(double, maxAp)
    ADV_HERO_QUERY(Resources, resources)
    ADV_HERO_QUERY(Stats, stats)
    ADV_HERO_QUERY(unsigned, buffCount)
#undef ADV_HERO_QUERY

    template<class T> bool is() const { return type().value_or(0) == T::typeId; }
    template<class T> Result<T> as() const {
        auto kind = type();
        if (!kind) return std::unexpected<SysStatus>(kind.error());
        if (*kind != T::typeId) return std::unexpected<SysStatus>(SysStatus::TypeMismatch);
        return T(id_);
    }
    SysStatus getstat(Stat field, double& out) const {
        unsigned data[2] = {id_, unsigned(field)};
        return detail::read(sys::stat, data, 2, out);
    }
    Result<double> stat(Stat field) const {
        unsigned data[2] = {id_, unsigned(field)};
        return detail::query<double>(sys::stat, data, 2);
    }
    SysStatus getbaseStat(Stat field, double& out) const {
        unsigned data[2] = {id_, unsigned(field)};
        return detail::read(sys::baseStat, data, 2, out);
    }
    Result<double> baseStat(Stat field) const {
        unsigned data[2] = {id_, unsigned(field)};
        return detail::query<double>(sys::baseStat, data, 2);
    }
    SysStatus gethas(Status status, unsigned& out) const {
        unsigned data[2] = {id_, unsigned(status)};
        return detail::read(sys::has, data, 2, out);
    }
    Result<unsigned> has(Status status) const {
        unsigned data[2] = {id_, unsigned(status)};
        return detail::query<unsigned>(sys::has, data, 2);
    }
    SysStatus getfind(unsigned kind, unsigned source, Buff& out) const {
        unsigned data[3] = {id_, kind, source};
        return detail::read(sys::find, data, 3, out);
    }
    Result<Buff> find(unsigned kind, unsigned source) const {
        unsigned data[3] = {id_, kind, source};
        return detail::query<Buff>(sys::find, data, 3);
    }
    // Reserve one header cell plus buffCount() IDs. IDs start at index 1.
    Result<unsigned> buffs(unsigned* data, unsigned cells) const {
        if (!cells) return std::unexpected<SysStatus>(SysStatus::BufferTooSmall);
        auto saved = data[0];
        data[0] = id_;
        auto result = detail::query<unsigned>(sys::buffs, data, cells);
        if (!result) data[0] = saved;
        return result;
    }
};
}
