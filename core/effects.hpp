#pragma once

#include "events.hpp"
#include <array>
#include <initializer_list>
#include <list>
#include <optional>

namespace adventure {

enum class Side { red, blue };
constexpr Side opposite(Side s) { return s == Side::red ? Side::blue : Side::red; }
struct UnitId {
    Side side;
    int slot;
    bool operator==(const UnitId&) const = default;
};
using SkillId = unsigned;

struct Modifier {
    double increase = 0, decrease = 0, add = 0, subtract = 0;
    void combine(const Modifier& m, int stacks) {
        increase += stacks * m.increase;
        // Layers within an instance add. Different debuffs reduce the remainder.
        if (m.decrease != 0)
            decrease = 1 - (1 - decrease) * std::max(0., 1 - stacks * m.decrease);
        add += stacks * m.add;
        subtract += stacks * m.subtract;
    }
    double apply(double base) const {
        return base * std::max(0., 1 + increase) * std::max(0., 1 - decrease) + add - subtract;
    }
};

enum class Stat { attack, armor, magicResist, agility, hpRegen, mpRegen, count };
using Attributes = std::array<double, static_cast<unsigned>(Stat::count)>;
struct Adjustment { Stat stat; Modifier modifier; };

enum class Kind : unsigned { stun, silence, blind, wound, stealth, taunt, unstoppable,
                             trainingMark = 0x01100, fortitude = 0x10100, armorBreak = 0x10102, chill = 0x10200 };
enum class Sign { negative, positive, neutral };
enum class Strength { weak, medium, strong, undispellable };
constexpr Sign defaultSign(Kind kind) {
    switch (kind) {
    case Kind::stealth:
    case Kind::fortitude:
    case Kind::taunt:
    case Kind::unstoppable:
        return Sign::positive;
    default:
        return Sign::negative;
    }
}
using BuffId = std::uint64_t;

struct Buff {
    Kind kind;
    UnitId source;
    Tick expires;
    SkillId skill = 0;
    Sign sign = defaultSign(kind);
    Strength threshold = Strength::medium;
    int stacks = 1;
    double intensity = 0;
    std::vector<Adjustment> adjustments{};
    BuffId id = 0;
};

// Owner is implicit. Pointers are valid only until the instance is removed.
class Effects {
public:
    explicit Effects(std::pmr::memory_resource* pool) : entries_(pool) {}
    const auto& all() const { return entries_; }
    bool has(Kind kind) const {
        return std::ranges::any_of(entries_, [=](const Buff& b) { return b.kind == kind; });
    }
    const Buff* find(Kind kind, UnitId source) const {
        for (const auto& b : entries_) if (b.kind == kind && b.source == source) return &b;
        return nullptr;
    }
    Buff* find(Kind kind, UnitId source) {
        for (auto& b : entries_) if (b.kind == kind && b.source == source) return &b;
        return nullptr;
    }
    BuffId add(Buff b) {
        if ((b.kind == Kind::stun || b.kind == Kind::silence || b.kind == Kind::blind ||
             b.kind == Kind::wound) && has(Kind::unstoppable)) return 0;
        b.id = ++sequence_;
        entries_.push_back(std::move(b));
        return sequence_;
    }
    bool remove(BuffId id) { return entries_.remove_if([=](auto& b) { return b.id == id; }); }
    void expire(Tick now) { entries_.remove_if([=](auto& b) { return b.expires <= now; }); }
    void clear() { entries_.clear(); }
    std::size_t purge(Sign sign, Strength power, std::initializer_list<Kind> kinds = {}) {
        return entries_.remove_if([=](const Buff& b) {
            return b.sign == sign && b.threshold != Strength::undispellable && b.threshold <= power &&
                (!kinds.size() || std::ranges::find(kinds, b.kind) != kinds.end());
        });
    }
    double evaluate(Stat stat, double base) const {
        Modifier m;
        for (const auto& b : entries_)
            for (const auto& a : b.adjustments)
                if (a.stat == stat) m.combine(a.modifier, b.stacks);
        return std::max(0., m.apply(base));
    }
    double healingFactor() const {
        double wound = 0;
        for (const auto& b : entries_)
            if (b.kind == Kind::wound) wound = std::max(wound, b.intensity);
        return std::max(0., 1 - wound);
    }

private:
    std::pmr::list<Buff> entries_;
    BuffId sequence_ = 0;
};

} // namespace adventure
