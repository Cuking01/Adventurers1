#pragma once

#include "events.hpp"
#include "trigger.hpp"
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
class Battle;
class Hero;
struct Buff;
struct Action;

// Read-only, valid only during the query. Dynamic modifiers cover the whole
// instance, so nonlinear stacking can use buff.stacks without double counting.
struct EffectQuery {
    const Battle& battle;
    const Hero& owner;
    const Buff& buff;
};
struct Adjustment {
    Stat stat;
    Modifier modifier{}; // Fixed per stack, including values captured on application.
    std::function<Modifier(const EffectQuery&)> compute{};
};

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

struct CostModifiers {
    Modifier ap{}, mp{}, cooldown{}; // Fixed cooldown offsets are seconds.
};
struct SkillAdjustment {
    std::optional<SkillId> skill; // Empty applies to all skills.
    CostModifiers fixed{};
    bool consumeOnCast = false;
    // nullopt skips the entire adjustment, including its consumption.
    std::function<std::optional<CostModifiers>(const EffectQuery&, const Action&)> compute{};
};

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
    std::optional<SkillAdjustment> cost{};
};

enum class EffectChange { applied, expired, purged, consumed, stealthBroken, death };
struct EffectEvent {
    const Buff& instance;
    EffectChange change;
    bool boundary; // First application or last removal of this kind on this owner.
};

// Owner is implicit. Pointers are valid only until the instance is removed.
class Effects {
public:
    explicit Effects(std::pmr::memory_resource* pool, const Tick& clock)
        : changed(pool), entries_(pool), clock_(clock) {}
    Effects(std::pmr::memory_resource*, const Tick&&) = delete;
    // Already committed. Instance data is valid only during the notification.
    Trigger<const EffectEvent> changed;
    BuffId latestId() const { return sequence_; }
    const Buff* find(BuffId id) const {
        for (const auto& b : entries_) if (b.id == id) return &b;
        return nullptr;
    }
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
        if (closed_ || b.expires <= clock_) return 0;
        if ((b.kind == Kind::stun || b.kind == Kind::silence || b.kind == Kind::blind ||
             b.kind == Kind::wound) && has(Kind::unstoppable)) return 0;
        const auto id = b.id = ++sequence_;
        const bool first = !changed.empty() && !has(b.kind);
        entries_.push_back(std::move(b));
        if (!changed.empty()) {
            // A nested listener may remove the new instance before dispatch returns.
            const Buff snapshot = entries_.back();
            changed.emit({snapshot, EffectChange::applied, first});
        }
        return id;
    }
    bool remove(BuffId id, EffectChange why = EffectChange::consumed) {
        auto it = std::ranges::find(entries_, id, &Buff::id);
        if (it == entries_.end()) return false;
        Buff removed = std::move(*it);
        entries_.erase(it);
        if (!changed.empty()) changed.emit({removed, why, !has(removed.kind)});
        return true;
    }
    void expire(Tick now) {
        removeMatching([=](const Buff& b) { return b.expires <= now; }, EffectChange::expired);
    }
    void clearOnDeath() {
        closed_ = true;
        removeMatching([](const Buff&) { return true; }, EffectChange::death);
    }
    void breakStealth(BuffId through) {
        removeMatching([=](const Buff& b) { return b.kind == Kind::stealth && b.id <= through; },
                       EffectChange::stealthBroken);
    }
    std::size_t purge(Sign sign, Strength power, std::initializer_list<Kind> kinds = {}) {
        return removeMatching([=](const Buff& b) {
            return b.sign == sign && b.threshold != Strength::undispellable && b.threshold <= power &&
                (!kinds.size() || std::ranges::find(kinds, b.kind) != kinds.end());
        }, EffectChange::purged);
    }
    double healingFactor() const {
        double wound = 0;
        for (const auto& b : entries_)
            if (b.kind == Kind::wound) wound = std::max(wound, b.intensity);
        return std::max(0., 1 - wound);
    }

private:
    template<class Match>
    std::size_t removeMatching(Match match, EffectChange why) {
        if (changed.empty()) return entries_.remove_if(match);
        // Never keep an iterator across callbacks. Newly added effects are not in this batch.
        std::pmr::vector<BuffId> ids(entries_.get_allocator().resource());
        for (const auto& b : entries_) if (match(b)) ids.push_back(b.id);
        std::size_t count = 0;
        for (auto id : ids) count += remove(id, why);
        return count;
    }
    std::pmr::list<Buff> entries_;
    const Tick& clock_;
    bool closed_ = false;
    BuffId sequence_ = 0;
};

} // namespace adventure
