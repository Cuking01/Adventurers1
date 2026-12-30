#pragma once

#include "events.hpp"
#include "trigger.hpp"
#include <array>
#include <initializer_list>
#include <optional>
#include <ranges>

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
    UnitId owner{}; // Assigned on insertion, even for copies of an existing effect.
};

enum class EffectChange { applied, expired, purged, consumed, stealthBroken, death };
struct EffectEvent {
    const Buff& instance;
    EffectChange change;
    bool boundary; // First application or last removal of this kind on this owner.
};

// One shared table per battle. Never recycle a handle, even when the pool
// immediately reuses the underlying storage. Slot zero is always invalid.
class BuffIndex {
    friend class Effects;
    std::pmr::vector<Buff*> slots_;
public:
    explicit BuffIndex(std::pmr::memory_resource* pool) : slots_(1, nullptr, pool) {}
    BuffIndex(const BuffIndex&) = delete;
    BuffIndex& operator=(const BuffIndex&) = delete;
    const Buff* find(BuffId id) const {
        return id < slots_.size() ? slots_[id] : nullptr;
    }
};

// Owns stable pool objects, ordered by application. A view is only valid
// until the next mutation. Buff pointers survive growth, not removal.
class Effects {
public:
    Effects(BuffIndex& index, UnitId owner, const Tick& clock)
        : changed(index.slots_.get_allocator().resource()), index_(index), owner_(owner),
          entries_(index.slots_.get_allocator()), clock_(clock) {}
    Effects(BuffIndex&, UnitId, const Tick&&) = delete;
    Effects(const Effects&) = delete;
    Effects& operator=(const Effects&) = delete;
    ~Effects() {
        for (auto* buff : entries_) destroy(buff);
    }
    // Already committed. Instance data is valid only during the notification.
    Trigger<const EffectEvent> changed;
    BuffId latestId() const { return latest_; }
    const Buff* find(BuffId id) const {
        const auto* buff = index_.find(id);
        return buff && buff->owner == owner_ ? buff : nullptr;
    }
    auto all() const {
        return entries_ | std::views::transform([](const Buff* buff) -> const Buff& { return *buff; });
    }
    bool has(Kind kind) const {
        return std::ranges::any_of(all(), [=](const Buff& b) { return b.kind == kind; });
    }
    const Buff* find(Kind kind, UnitId source) const {
        for (const auto& b : all()) if (b.kind == kind && b.source == source) return &b;
        return nullptr;
    }
    Buff* find(Kind kind, UnitId source) {
        for (auto* b : entries_) if (b->kind == kind && b->source == source) return b;
        return nullptr;
    }
    BuffId add(Buff b) {
        if (closed_ || b.expires <= clock_) return 0;
        if ((b.kind == Kind::stun || b.kind == Kind::silence || b.kind == Kind::blind ||
             b.kind == Kind::wound) && has(Kind::unstoppable)) return 0;
        const bool first = !changed.empty() && !has(b.kind);
        auto& slots = index_.slots_;
        const auto id = b.id = slots.size();
        b.owner = owner_;
        slots.push_back(nullptr);
        try {
            slots.back() = entries_.get_allocator().new_object<Buff>(std::move(b));
            entries_.push_back(slots.back());
        } catch (...) {
            if (slots.back()) destroy(slots.back());
            slots.pop_back();
            throw;
        }
        latest_ = id;
        if (!changed.empty()) {
            // A nested listener may remove the new instance before dispatch returns.
            const Buff snapshot = *entries_.back();
            changed.emit({snapshot, EffectChange::applied, first});
        }
        return id;
    }
    bool remove(BuffId id, EffectChange why = EffectChange::consumed) {
        auto it = std::ranges::lower_bound(entries_, id, {}, &Buff::id);
        if (it == entries_.end() || (*it)->id != id) return false;
        auto* instance = *it;
        Buff removed = std::move(*instance);
        entries_.erase(it);
        destroy(instance);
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
        for (const auto& b : all())
            if (b.kind == Kind::wound) wound = std::max(wound, b.intensity);
        return std::max(0., 1 - wound);
    }

private:
    void destroy(Buff* buff) {
        index_.slots_[buff->id] = nullptr;
        entries_.get_allocator().delete_object(buff);
    }
    template<class Match>
    std::size_t removeMatching(Match match, EffectChange why) {
        if (changed.empty()) {
            return std::erase_if(entries_, [&](Buff* b) {
                if (!match(*b)) return false;
                destroy(b);
                return true;
            });
        }
        // Never keep an iterator across callbacks. Newly added effects are not in this batch.
        std::pmr::vector<BuffId> ids(entries_.get_allocator().resource());
        for (const auto& b : all()) if (match(b)) ids.push_back(b.id);
        std::size_t count = 0;
        for (auto id : ids) count += remove(id, why);
        return count;
    }
    BuffIndex& index_;
    UnitId owner_;
    std::pmr::vector<Buff*> entries_;
    const Tick& clock_;
    bool closed_ = false;
    BuffId latest_ = 0;
};

} // namespace adventure
