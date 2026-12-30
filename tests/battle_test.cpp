#include "training.hpp"
#include <climits>
#include <cmath>
#include <iostream>

namespace {
using namespace adventure;
using namespace adventure::training;
constexpr UnitId a{Side::red, 0}, b{Side::blue, 0}, c{Side::blue, 1};
constexpr Options redFirst{.first = Side::red};
#define CHECK(...) do { if (!(__VA_ARGS__)) throw std::runtime_error( \
    std::to_string(__LINE__) + " failed: " #__VA_ARGS__); } while (false)

struct Accounting : std::pmr::memory_resource {
    int live = 0;
    void* do_allocate(std::size_t n, std::size_t alignment) override {
        ++live;
        return std::pmr::new_delete_resource()->allocate(n, alignment);
    }
    void do_deallocate(void* p, std::size_t n, std::size_t alignment) override {
        --live;
        std::pmr::new_delete_resource()->deallocate(p, n, alignment);
    }
    bool do_is_equal(const memory_resource& other) const noexcept override { return this == &other; }
};

void pool() {
    Accounting upstream;
    {
        BattlePool pool(&upstream);
        for (std::size_t n : {1, 16, 17, 255, 256, 257}) {
            void* p = pool.allocate(n, 16);
            CHECK(reinterpret_cast<std::uintptr_t>(p) % 16 == 0);
            pool.deallocate(p, n, 16);
            auto* q = pool.allocate(n, 16);
            if (n <= 256) CHECK(q == p);
            pool.deallocate(q, n, 16);
        }
        struct alignas(64) Wide { int value; };
        std::pmr::polymorphic_allocator<> alloc(&pool);
        auto* wide = alloc.new_object<Wide>();
        CHECK(reinterpret_cast<std::uintptr_t>(wide) % 64 == 0);
        alloc.delete_object(wide);
        struct Throws { Throws() { throw 1; } };
        void* slot = pool.allocate(8);
        pool.deallocate(slot, 8);
        try { (void)alloc.new_object<Throws>(); } catch (int) {}
        auto* x = alloc.new_object<int>(42);
        CHECK(x == slot && *x == 42);
        alloc.delete_object(x);
        CHECK(upstream.live > 0);
    }
    CHECK(upstream.live == 0);
}

static_assert(std::is_abstract_v<Hero> && std::has_virtual_destructor_v<Hero>);
static_assert(std::same_as<std::ranges::range_reference_t<decltype(std::declval<const Team&>().units())>,
                           const Hero&>);

struct Life {
    int alive = 0;
    std::vector<UnitId> initialized;
};

class alignas(64) Probe final : public Hero {
    Life& life_;
public:
    int casts = 0;
    Probe(HeroContext ctx, Life& life)
        : Hero(ctx), life_(life) { ++life_.alive; }
    ~Probe() override { --life_.alive; }
private:
    void initialize() override {
        CHECK(life_.alive == 3 && battle().hero(c).id == c);
        life_.initialized.push_back(id);
    }
    void adjustCost(const Action& action, CostModifiers& cost) const override {
        if (auto target = std::get_if<UnitId>(&action.aim); target && target->slot == 1) cost.ap.add += 1;
    }
    std::string_view extraCheck(const Action& action) const override {
        if (auto target = std::get_if<UnitId>(&action.aim); target && target->slot == 1)
            return "未解锁";
        return {};
    }
    void cast(const Action&) override { ++casts; }
};

void heroLifetime() {
    Life life;
    auto spec = guard();
    spec.create = [&](HeroContext ctx) {
        return makeHero<Probe>(ctx, life);
    };
    Accounting upstream;
    {
        Battle owner({guard()}, {mage()});
        BattlePool resource(&upstream);
        auto ptr = spec.create({owner, a, spec, &resource});
        CHECK(reinterpret_cast<std::uintptr_t>(ptr.get()) % alignof(Probe) == 0);
        CHECK(upstream.live >= 1 && life.alive == 1);
        const auto allocated = upstream.live;
        ptr.reset();
        CHECK(upstream.live < allocated && life.alive == 0);
    }
    CHECK(upstream.live == 0);
    {
        Battle game({spec}, {spec, spec}, redFirst);
        CHECK(life.initialized == std::vector<UnitId>{a, b, c});
        auto* first = &game.hero(a);
        CHECK(first->cost({a, 0x1101, c}).ap == 43);
        CHECK(game.rejection(a.side, {a, 0x1101, c}) == "未解锁");
        game.step(choose);
        CHECK(dynamic_cast<const Probe&>(*first).casts == 1);
        CHECK(dynamic_cast<const Probe&>(game.hero(b)).casts == 0);
        game.deal({b, a, 1, 999, DamageType::pure});
        CHECK(game.step({}) == Outcome::blue);
        CHECK(!game.alive(a) && first == &game.hero(a) && life.alive == 3);
        try { (void)game.hero({a.side, 1}); CHECK(false); } catch (const std::out_of_range&) {}
    }
    CHECK(life.alive == 0);
    auto invalid = spec;
    invalid.initialMp = -1;
    try { Battle partial({spec}, {invalid}); CHECK(false); }
    catch (const std::invalid_argument&) {}
    CHECK(life.alive == 0);
    Battle demo({guard()}, {mage()});
    CHECK(dynamic_cast<TrainingGuard*>(&demo.hero(a)));
    CHECK(dynamic_cast<TrainingMage*>(&demo.hero(b)));
}

void triggers() {
    Trigger<std::string> t;
    auto skip = t.add([](auto& s) { s += 'X'; });
    t.add([&](auto& s) {
        s += 'A';
        if (t.remove(skip)) t.add([](auto& out) { out += 'D'; });
    }, priority::intercept);
    t.add([](auto& s) { s += 'B'; });
    t.add([](auto& s) { s += 'C'; });
    std::string order;
    t.emit(order);
    CHECK(order == "ABC");
    t.emit(order);
    CHECK(order == "ABCABCD");

    Trigger<int> nested;
    Trigger<int>::Id own{};
    own = nested.add([&](int& n) {
        nested.remove(own);
        nested.add([](int& x) { ++x; });
        nested.emit(n);
    });
    int n = 0;
    nested.emit(n);
    CHECK(n == 1);
}

void queue() {
    Battle game({mage()}, {mage()}, redFirst);
    std::string order;
    auto& events = game.events;
    Events::Id cancelled{};
    events.schedule(1, [&] {
        order += 'A';
        CHECK(events.cancel(cancelled));
        events.next([&] { order += 'B'; });
        events.next([&] { order += 'D'; });
        events.later([&] { order += 'E'; });
        order += 'a';
    });
    events.schedule(1, [&] { order += 'C'; });
    cancelled = events.schedule(1, [&] { order += 'X'; });
    game.step({});
    CHECK(order.empty());
    game.step({});
    CHECK(order == "AaBDCE");
    CHECK(!events.cancel(cancelled));
    Events::Task loop = [&] { events.later(loop); };
    events.later(loop);
    try { game.step({}); CHECK(false); }
    catch (const std::runtime_error& e) { CHECK(std::string_view(e.what()) == "event budget exceeded"); }
}

void turns() {
    auto h = mage();
    h.initialMp = h.initialAp = 0;
    Battle game({h}, {h}, {.first = Side::red, .limit = 6});
    game.hero(b).effects.add({Kind::stun, a, 4});
    CHECK(game.active() == Side::red);
    game.step({});
    CHECK(game.active() == Side::blue);
    game.step({});
    CHECK(game.hero(a).ap == 0 && game.hero(b).ap == 0);
    game.step({});
    CHECK(std::abs(game.hero(a).ap - 1.55) < epsilon && game.hero(b).mp == 0);
    game.step({});
    CHECK(game.hero(b).ap == 0 && game.hero(b).mp > 0);
    int calls = 0;
    game.step([&](const Battle&, Side) { ++calls; return Action{b, 0, a}; });
    CHECK(calls == 1 && game.report().back().style == Style::warning);
    CHECK(game.step({}) == Outcome::draw && game.hero(b).ap > 0);

    Battle cast({h}, {h}, redFirst);
    auto& actor = cast.hero(a);
    actor.ap = 24 - epsilon/2;
    Action attack{a, h.skills[1].id, b};
    cast.step([&](const Battle&, Side) { return attack; });
    CHECK(actor.ap == 0 && std::abs(actor.remainingCooldown(attack.skill) - .575) < epsilon);
    actor.ap = 100;
    CHECK(cast.rejection(a.side, attack) == "冷却中");
    while (cast.tick() < 24) cast.step({});
    CHECK(cast.rejection(a.side, attack).empty());
}

void fractionalCooldown() {
    auto spec = guard();
    spec.skills[0].initialCooldown = .04;
    spec.skills[0].cooldown = .235;
    Battle game({spec}, {mage()}, redFirst);
    auto& actor = game.hero(a);
    const Action shield{a, 0x1101, b};
    const auto left = [&] { return actor.remainingCooldown(shield.skill); };
    game.step({});
    CHECK(std::abs(left() - .015) < epsilon && game.rejection(a.side, shield) == "冷却中");
    game.step({});
    CHECK(left() == 0);
    Buff bonus{Kind::trainingMark, a, 10};
    bonus.cost = SkillAdjustment{.skill = shield.skill, .fixed = {.cooldown = {.subtract = .015}}};
    actor.effects.add(bonus);
    CHECK(std::abs(actor.cost(shield).cooldown - .22) < epsilon);
    game.step([&](const Battle&, Side) { return shield; });
    CHECK(std::abs(left() - .195) < epsilon);
    for (int i = 0; i < 3; ++i) actor.reduceCooldown(shield.skill, .04);
    CHECK(std::abs(left() - .075) < epsilon);
    while (game.tick() < 6) {
        CHECK(game.rejection(a.side, shield) == "冷却中");
        game.step({});
    }
    CHECK(left() == 0 && game.rejection(a.side, shield).empty());
}

void effects() {
    Battle game({mage()}, {mage(), mage(), mage()}, redFirst);
    auto& e = game.hero(b).effects;
    e.add({Kind::taunt, b, 10, 0, Sign::positive});
    CHECK(!game.canTarget(a, c));
    auto hide = e.add({Kind::stealth, b, 10, 0, Sign::positive});
    CHECK(game.canTarget(a, c) && !game.canTarget(a, b));
    CHECK(game.area({b.side, 0}, 2).size() == 2);
    e.remove(hide);
    CHECK(!game.canTarget(a, c) && game.canTarget(a, b));
    game.deal({a, c, 0, 1000});
    CHECK(game.area({b.side, 0}, 2) == std::vector<UnitId>{b});
    CHECK(game.area({b.side, 1}, 2).front().slot == 2);
    CHECK(game.team(b.side).line.size == 3);

    e.add({Kind::stun, a, 3});
    e.add({Kind::stun, a, 5, 0, Sign::negative, Strength::strong});
    e.add({Kind::silence, a, 2});
    e.add({Kind::trainingMark, a, 8, 0, Sign::neutral});
    CHECK(e.purge(Sign::negative, Strength::medium, {Kind::stun}) == 1);
    CHECK(e.has(Kind::stun) && e.has(Kind::silence));
    CHECK(e.purge(Sign::negative, Strength::strong) == 2);
    CHECK(e.has(Kind::trainingMark) && e.has(Kind::taunt));
    e.add({Kind::trainingMark, b, 5, 0, Sign::negative, Strength::undispellable, 2, 0,
           {{Stat::attack, {.add = 3}}, {Stat::agility, {.decrease = .1}}}});
    CHECK(e.find(Kind::trainingMark, b)->stacks == 2 && e.find(Kind::trainingMark, a)->stacks == 1);
    CHECK(e.purge(Sign::negative, Strength::strong) == 0);
    CHECK(game.hero(b).stat(Stat::attack) == 30 && game.hero(b).stat(Stat::agility) == 31 * .8);
    e.add({Kind::wound, a, 9, 0, Sign::negative, Strength::medium, 1, .2});
    e.add({Kind::wound, a, 5, 0, Sign::negative, Strength::medium, 1, .6});
    game.hero(b).hp = 10;
    CHECK(game.heal(b, 10) == 4);
    e.expire(5);
    CHECK(game.heal(b, 10) == 8 && game.hero(b).stat(Stat::attack) == 24);
    e.add({Kind::unstoppable, b, 9, 0, Sign::positive});
    CHECK(!e.add({Kind::blind, a, 8}) && e.has(Kind::wound));
}

void damage() {
    auto h = mage();
    h.stats[static_cast<unsigned>(Stat::armor)] = 100;
    Battle game({h}, {h}, redFirst);
    auto dodge = game.hero(b).beforeDamage.add([](Damage& d) { d.cancelled = true; }, priority::intercept);
    int modifiers = 0;
    game.hero(b).beforeDamage.add([&](Damage&) { ++modifiers; }, priority::modify);
    CHECK(!game.deal({a, b, 1, 100}, [](auto&) { CHECK(false); }).hit);
    CHECK(!modifiers);
    game.hero(b).beforeDamage.remove(dodge);
    CHECK(game.deal({a, b, 1, 100}).lost == 50);
    game.hero(b).beforeDamage.add([](Damage& d) { d.modifier.decrease += .25; });
    CHECK(game.deal({a, b, 1, 100, DamageType::pure}).lost == 75);
    double hp = game.hero(b).hp;
    game.hero(b).beforeDeath.add([](Fatal& fatal) { fatal.saveHp = 1; });
    auto saved = game.deal({a, b, 1, 1000});
    CHECK(!saved.lethal && saved.lost == hp - 1 && game.hero(b).hp == 1);
}

void castRules() {
    auto spec = guard();
    spec.skills[0].rules = {.ignoreStun = true, .ignoreSilence = true, .ignoreTaunt = true};
    spec.stats[static_cast<unsigned>(Stat::mpRegen)] = 0;
    Battle game({spec}, {mage(), mage()}, redFirst);
    auto& h = game.hero(a);
    Action shield{a, 0x1101, c};
    game.hero(b).effects.add({Kind::taunt, b, 100});
    CHECK(!game.canTarget(a, c));
    h.effects.add({Kind::stun, b, 100});
    h.effects.add({Kind::silence, b, 100});
    CHECK(game.rejection(a.side, {a, 0x1102, b}) == "眩晕");
    auto hidden = game.hero(c).effects.add({Kind::stealth, c, 10});
    CHECK(game.rejection(a.side, shield) == "目标不可选");
    game.hero(c).effects.remove(hidden);

    Buff discount{Kind::trainingMark, a, 100};
    discount.cost = SkillAdjustment{shield.skill, {{.subtract = 10}, {.decrease = .5},
                                     {.decrease = .2}}, true};
    const auto coupon = h.effects.add(discount);
    const auto stealth = h.effects.add({Kind::stealth, a, 100});
    h.mp = 11;
    h.ap = 32;
    int uses = 0, builds = 0;
    h.usedSkill.add([&](const CastEvent& use) {
        CHECK(++uses == 1 && builds == 0 && use.action.skill == shield.skill);
        CHECK(use.paid.ap == 32 && use.paid.mp == 12 && use.paid.cooldown == 2);
        CHECK(h.ap == 0 && h.mp == 0 && std::abs(h.remainingCooldown(shield.skill) - 2) < epsilon && h.lastCast[0] == 2);
        CHECK(!h.effects.find(coupon) && h.effects.find(stealth));
        h.effects.add({Kind::stealth, a, 100});
    });
    h.buildDamage.add([&](DamageBuild& hit) {
        CHECK(uses == 1 && h.effects.find(stealth));
        ++builds;
        hit.addition.add([](const DamageResult&) { CHECK(false); });
    });
    game.hero(c).beforeDamage.add([](Damage& hit) { hit.cancelled = true; });
    for (int i = 0; i < 10; ++i) {
        CHECK(h.cost(shield).mp == 12 && h.cost({a, 0x1102, b}).ap == 25);
        CHECK(game.rejection(a.side, shield) == "资源不足");
    }
    auto chooseShield = [&](const Battle&, Side) { return shield; };
    game.step(chooseShield);
    CHECK(!uses && !builds && h.effects.find(coupon) && h.effects.find(stealth));
    game.step({});
    h.mp = 12;
    game.step(chooseShield);
    CHECK(uses == 1 && builds == 1 && !game.hero(c).effects.has(Kind::stun));
    CHECK(!h.effects.find(stealth) && h.effects.has(Kind::stealth));
    CHECK(h.cost(shield).cooldown == 2.5 && std::abs(h.remainingCooldown(shield.skill) - 1.975) < epsilon);
    CHECK(h.restoreAp(120) == 100 && game.restoreAp(a, 10) == 0);
    CHECK(h.reduceCooldown(shield.skill, .5) == .5 && std::abs(h.remainingCooldown(shield.skill) - 1.475) < epsilon);
    CHECK(std::abs(h.reduceCooldown(shield.skill, 2.5) - 1.475) < epsilon);
    game.step({});
    CHECK(!h.reduceCooldown(shield.skill, 1) && h.remainingCooldown(shield.skill) == 0 && h.lastCast[0] == 2);
}

void queries() {
    Battle game({guard()}, {mage(), mage()}, redFirst);
    auto& h = game.hero(a);
    auto& source = game.hero(b);
    Buff effect{Kind::trainingMark, b, 100};
    effect.stacks = 2;
    effect.adjustments = {
        {.stat = Stat::attack, .compute = [](const EffectQuery& q) {
            return Modifier{.add = q.battle.hero(q.buff.source).stat(Stat::armor) +
                                    q.buff.stacks * q.buff.stacks};
        }},
        {.stat = Stat::agility, .modifier = {.add = source.stat(Stat::armor)}}
    };
    effect.cost = SkillAdjustment{
        .skill = 0x1101, .consumeOnCast = true,
        .compute = [](const EffectQuery& q, const Action& action) -> std::optional<CostModifiers> {
            auto target = std::get_if<UnitId>(&action.aim);
            if (!target || *target != q.buff.source) return std::nullopt;
            return CostModifiers{.ap = {.subtract = q.owner.stat(Stat::attack) / 2}};
        }
    };
    const auto id = h.effects.add(effect);
    CHECK(h.stat(Stat::attack) == 41 && h.stat(Stat::agility) == 60);
    source.effects.add({Kind::armorBreak, a, 50, 0, Sign::negative, Strength::medium,
                        1, 0, {{Stat::armor, {.subtract = 5}}}});
    CHECK(h.stat(Stat::attack) == 36 && h.stat(Stat::agility) == 60);

    Buff recursive{Kind::trainingMark, a, 100};
    recursive.adjustments.push_back({.stat = Stat::armor, .compute = [](const EffectQuery& q) {
        return Modifier{.add = q.battle.hero(q.buff.source).stat(Stat::attack)};
    }});
    auto cycle = source.effects.add(recursive);
    try { (void)h.stat(Stat::attack); CHECK(false); }
    catch (const std::logic_error& e) { CHECK(std::string_view(e.what()).starts_with("cyclic")); }
    CHECK(source.effects.remove(cycle));
    Action discounted{a, 0x1101, b};
    Action ordinary{a, 0x1101, c};
    for (int i = 0; i < 10; ++i) {
        CHECK(h.cost(discounted).ap == 24 && h.cost(ordinary).ap == 42);
        CHECK(game.rejection(a.side, discounted).empty());
    }

    Battle replay({guard()}, {mage(), mage()}, redFirst);
    CHECK(!game.chance(0));
    for (int i = 0; i < 64; ++i) {
        CHECK(game.chance(.35) == replay.chance(.35));
        int roll = game.randomInt(-2, 6);
        CHECK(roll >= -2 && roll <= 6 && roll == replay.randomInt(-2, 6));
    }
    CHECK(game.chance(1) && game.randomInt(4, 4) == 4);
    try { game.randomInt(1, 0); CHECK(false); } catch (const std::invalid_argument&) {}

    // A different victim and an unrelated ally never receive these callbacks.
    auto before = source.beforeDamage.add([](Damage&) { CHECK(false); });
    auto after = source.damaged.add([](const DamageResult&) { CHECK(false); });
    source.dealt.add([](const DamageResult&) { CHECK(false); });
    source.usedSkill.add([](const CastEvent&) { CHECK(false); });
    game.step([&](const Battle&, Side) { return ordinary; });
    CHECK(h.ap == 58 && h.effects.find(id));
    game.step({});
    h.reduceCooldown(discounted.skill, 2.5);
    game.hero(c).beforeDamage.add([](Damage&) { CHECK(false); });
    // Remove the isolation probes before targeting their owner.
    source.beforeDamage.remove(before);
    source.damaged.remove(after);
    source.effects.remove(source.effects.find(Kind::armorBreak, a)->id);
    CHECK(h.cost(discounted).ap == 21.5);
    game.step([&](const Battle&, Side) { return discounted; });
    CHECK(!h.effects.find(id));
    CHECK(h.stat(Stat::attack) == 22 && h.stat(Stat::agility) == 30);
}

void buffIndex() {
    Battle game({mage()}, {mage()}, redFirst);
    auto& left = game.hero(a).effects;
    auto& right = game.hero(b).effects;
    CHECK(!game.buff(0) && !game.buff(~BuffId{}));
    const auto id = left.add({Kind::chill, b, 5});
    const auto* original = game.buff(id);
    CHECK(original && original->owner == a && original->source == b);
    const auto other = right.add(*original);
    CHECK(other > id && game.buff(other)->owner == b);
    CHECK(!right.find(id) && !right.remove(id) && !left.find(other));
    CHECK(left.latestId() == id && right.latestId() == other);

    // Grow both arrays; neither a refresh nor compaction invalidates survivors.
    for (int n = 0; n < 100; ++n) {
        left.add({Kind::stun, b, n + 1});
        right.add({Kind::wound, a, 100});
    }
    auto* chill = left.find(Kind::chill, b);
    CHECK(chill == original);
    ++chill->stacks;
    chill->expires = 50;
    left.expire(40);
    CHECK(game.buff(id) == original && original->stacks == 2);
    CHECK(left.all().size() == 61 && !game.buff(other + 1));
    CHECK(right.purge(Sign::negative, Strength::strong) == 101);
    CHECK(!game.buff(other) && !game.buff(right.latestId()));
    BuffId last = 0;
    for (const auto& buff : left.all()) {
        CHECK(buff.id > last && game.buff(buff.id) == &buff && left.find(buff.id) == &buff);
        last = buff.id;
    }
    CHECK(left.remove(id) && !game.buff(id));
    const auto fresh = left.add({Kind::chill, b, 55});
    CHECK(fresh > last && !game.buff(id));
    left.clearOnDeath();
    CHECK(!game.buff(fresh) && !game.buff(last) && left.all().empty());

    // A nested removal can release the pool slot and create another object
    // before subsequent listeners observe the original application snapshot.
    BuffId replacement = 0;
    right.changed.add([&](const EffectEvent& e) {
        CHECK(e.instance.owner == b);
        if (e.change == EffectChange::applied) {
            CHECK(game.buff(e.instance.id));
            if (e.instance.kind == Kind::stun) CHECK(right.remove(e.instance.id));
        } else {
            CHECK(!game.buff(e.instance.id));
            replacement = right.add({Kind::stealth, b, 100});
        }
    });
    right.changed.add([&](const EffectEvent& e) {
        if (e.change == EffectChange::applied && e.instance.kind == Kind::stun)
            CHECK(!game.buff(e.instance.id) && game.buff(replacement));
    });
    const auto transient = right.add({Kind::stun, a, 90});
    CHECK(!game.buff(transient) && replacement > transient && right.latestId() == replacement);
    CHECK(right.all().size() == 1 && game.buff(replacement)->kind == Kind::stealth);
}

void effectLifetime() {
    Battle game({mage()}, {mage()}, redFirst);
    auto& effects = game.hero(a).effects;
    std::string trace;
    effects.changed.add([&](const EffectEvent& e) {
        switch (e.change) {
        case EffectChange::applied: trace += e.boundary ? '+' : 'a'; break;
        case EffectChange::purged:
            CHECK(!effects.find(e.instance.id));
            trace += e.boundary ? '-' : 'p';
            if (trace == "+ap") effects.add({Kind::stun, b, 1});
            break;
        case EffectChange::expired: CHECK(e.boundary); trace += 'x'; break;
        case EffectChange::death:
            CHECK(!effects.add({Kind::stun, b, 100}));
            trace += 'd';
            break;
        default: CHECK(false);
        }
    });
    CHECK(!effects.add({Kind::stun, b, 0}));
    effects.add({Kind::stun, b, 10});
    effects.add({Kind::stun, b, 10});
    // Only add one replacement while removing the original pair.
    effects.purge(Sign::negative, Strength::strong);
    CHECK(trace == "+apap" && effects.all().size() == 1);
    game.step({});
    game.step({});
    CHECK(trace == "+apapx");
    effects.add({Kind::taunt, a, 40});
    game.deal({b, a, 1, 999});
    game.step({});
    CHECK(trace.ends_with("+d") && effects.all().empty());
}

void damageBuild() {
    static_assert(!std::is_move_constructible_v<Damage> && std::copyable<DamageResult>);
    auto spec = mage();
    spec.stats[static_cast<unsigned>(Stat::armor)] = 30;
    Battle game({mage()}, {spec}, redFirst);
    auto& target = game.hero(b);
    target.effects.add({Kind::armorBreak, a, 20, 0, Sign::negative, Strength::medium,
                        1, 0, {{Stat::armor, {.decrease = .2}}}});
    std::string order;
    auto& actor = game.hero(a);
    auto listener = actor.buildDamage.add([&](DamageBuild& build) {
        CHECK(build.damage.target == b && build.damage.penetration == 0);
        order += 'B';
        build.addition.add([&](const DamageResult& hit) {
            CHECK(hit.damage.penetration == 10);
            order += 'A';
        });
    });
    game.hero(b).damaged.add([&](auto&) { order += 'H'; });
    game.hero(a).dealt.add([&](auto&) { order += 'D'; });
    auto damage = actor.makeDamage(b, 42, 114);
    CHECK(order == "B");
    damage.penetration = 10;
    damage.addition.add([&](auto&) { order += 'S'; });
    damage.addition.add([&](auto&) { order += 'P'; }, priority::modify);
    CHECK(std::abs(damage.act().lost - 100) < epsilon && order == "BPASHD");
    try { damage.act(); CHECK(false); } catch (const std::logic_error&) {}
    actor.buildDamage.remove(listener);
    CHECK(std::abs(game.deal({a, b, 42, 124}).lost - 100) < epsilon);
    CHECK(target.stat(Stat::armor) == 24);
    auto next = actor.makeDamage(b, 42, 11);
    next.penetrationRatio = .5;
    next.penetration = 2;
    CHECK(std::abs(next.act().lost - 10) < epsilon);

    target.hp = 10;
    game.hero(b).beforeDeath.add([&](Fatal& fatal) {
        game.deal({a, b, 1, 3, DamageType::pure});
        fatal.saveHp = 1;
    });
    try { game.deal({a, b, 1, 10, DamageType::pure}); CHECK(false); }
    catch (const std::logic_error& e) {
        CHECK(std::string_view(e.what()) == "beforeDeath changed victim HP or life state");
    }
}

void deaths() {
    Battle game({mage()}, {mage()}, redFirst);
    game.hero(a).hp = game.hero(b).hp = 10;
    std::string trace;
    game.hero(a).damaged.add([&](const DamageResult& hit) {
        CHECK(hit.lethal && !game.alive(a) && hit.damage.origin == Origin::indirect);
        trace += 'R';
    });
    game.hero(b).damaged.add([&](const DamageResult& hit) {
        CHECK(hit.lethal && !game.alive(b) && hit.damage.origin == Origin::direct);
        trace += 'H';
        CHECK(!game.heal(b, 10));
        CHECK(!game.deal({a, b, 1, 42}).hit);
        game.deal({b, a, 2, 10, DamageType::pure, Origin::indirect});
        CHECK(!game.alive(a));
        trace += 'h';
    });
    game.died.add([&](UnitId id) {
        if (id == b) {
            CHECK(game.hero(b).effects.find(Kind::trainingMark, a)->stacks == 5);
            trace += 'B';
        } else trace += 'A';
    });
    game.events.later([&] {
        game.deal({a, b, 1, 10 - epsilon/2, DamageType::pure}, [&](auto&) {
            trace += 'M';
            game.hero(b).effects.add({Kind::trainingMark, a, 10, 1, Sign::negative, Strength::medium, 5});
        });
        CHECK(trace == "MHRh");
    });
    CHECK(game.step({}) == Outcome::draw);
    CHECK(trace == "MHRhBA" && game.hero(b).effects.all().empty());
}

void combo() {
    Battle game({mage()}, {guard()}, redFirst);
    game.hero(a).hp = 1;
    int strikes = 0;
    game.events.later([&] {
        for (int i = 0; i < 3 && game.alive(a); ++i) {
            ++strikes;
            game.deal({a, b, 7, 10});
        }
    });
    CHECK(game.step({}) == Outcome::blue && strikes == 1);

    Battle loop({mage()}, {mage()});
    loop.hero(b).damaged.add([&](const DamageResult& r) { loop.deal(r.damage); });
    try { loop.deal({a, b, 7, 1}); CHECK(false); }
    catch (const std::runtime_error& e) { CHECK(std::string_view(e.what()) == "damage depth exceeded"); }
}

void streams() {
    // Checked against libsodium crypto_stream_chacha20_xor_ic on zero input.
    RandomStream zero(0);
    for (auto word : {0x903df1a0ade0b876ULL, 0x28bd8653e56a5d40ULL,
                      0x1aed8da0b819d2bdULL, 0xc70d778bccef36a8ULL,
                      0x8d4857517c5941daULL, 0x374ad8b83fe02477ULL,
                      0x1ca11815f4b8436aULL, 0x8665eeb269b687c3ULL})
        CHECK(zero() == word);
    const auto key = Seed::parse("0x1f1e1d1c1b1a191817161514131211100f0e0d0c0b0a09080706050403020100");
    CHECK(Seed::parse(key.str()) == key);
    RandomStream high(key, 0x8877665544332211ULL, 0xffffffff);
    CHECK(high() == 0x668ced3a5907fc70ULL);
    for (int i = 1; i < 8; ++i) high();
    CHECK(high() == 0x153410143a3cbdb8ULL);
    RandomStream last(key, 0, UINT64_MAX);
    for (int i = 0; i < 8; ++i) last();
    try { last(); CHECK(false); } catch (const std::overflow_error&) {}

    auto seed = Seed::parse("18446744073709551615");
    CHECK(seed == Seed(UINT64_MAX));
    CHECK(++seed == Seed::parse("0x10000000000000000"));
    for (auto bad : {"", "-1", "0x", "1a", "18446744073709551616",
                     "0x10000000000000000000000000000000000000000000000000000000000000000"})
        try { Seed::parse(bad); CHECK(false); } catch (const std::invalid_argument&) {}
    auto fresh = Seed::generate();
    CHECK(Seed::parse(fresh.str()) == fresh);

    Battle game({guard()}, {mage()}, {.seed = 0, .first = Side::red});
    auto red = game.scriptRandom(Side::red);
    auto blue = game.scriptRandom(Side::blue);
    CHECK(red() == 0xfb7815c6d6df3fefULL);
    for (int i = 0; i < 500; ++i) red();
    CHECK(blue() == 0x72702844b7b9c5d0ULL);
    CHECK(!game.chance(0));
    CHECK(game.randomInt(INT_MIN, INT_MAX) == 769702006);
    CHECK(game.randomInt(-2, 6) == 0);
    CHECK(game.chance(.5) && !game.chance(.5));
}

void simulate() {
    for (unsigned seed = 1; seed <= 32; ++seed) {
        Battle one({guard()}, {mage()}, {.seed = seed});
        Battle two({guard()}, {mage()}, {.seed = seed, .record = false});
        CHECK(one.run(choose, choose) == two.run(choose, choose));
        CHECK(one.tick() == two.tick() && two.report().empty() && one.tick() < 4000);
        CHECK(one.hero(a).hp == two.hero(a).hp && one.hero(b).hp == two.hero(b).hp);
    }
    for (int size = 1; size <= 5; ++size) {
        Battle game(std::vector<HeroSpec>(size, mage()), std::vector<HeroSpec>(6 - size, guard()));
        CHECK(game.run(choose, choose) != Outcome::running && game.tick() < 4000);
    }
}
} // namespace

int main() {
    try {
        pool();
        heroLifetime();
        triggers();
        queue();
        turns();
        fractionalCooldown();
        effects();
        damage();
        castRules();
        queries();
        buffIndex();
        effectLifetime();
        damageBuild();
        deaths();
        combo();
        streams();
        simulate();
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
