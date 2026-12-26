#include "training.hpp"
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
    CHECK(actor.ap == 0 && actor.readyAt[1] == 24);
    actor.ap = 100;
    CHECK(cast.rejection(a.side, attack) == "冷却中");
    while (cast.tick() < 24) cast.step({});
    CHECK(cast.rejection(a.side, attack).empty());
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
    CHECK(e.evaluate(Stat::attack, 10) == 16 && e.evaluate(Stat::agility, 10) == 8);
    e.add({Kind::wound, a, 9, 0, Sign::negative, Strength::medium, 1, .2});
    e.add({Kind::wound, a, 5, 0, Sign::negative, Strength::medium, 1, .6});
    game.hero(b).hp = 10;
    CHECK(game.heal(b, 10) == 4);
    e.expire(5);
    CHECK(game.heal(b, 10) == 8 && e.evaluate(Stat::attack, 10) == 10);
    e.add({Kind::unstoppable, b, 9, 0, Sign::positive});
    CHECK(!e.add({Kind::blind, a, 8}) && e.has(Kind::wound));
}

void damage() {
    auto h = mage();
    h.stats[static_cast<unsigned>(Stat::armor)] = 100;
    Battle game({h}, {h}, redFirst);
    auto dodge = game.beforeDamage.add([](Damage& d) { d.cancelled = true; }, priority::intercept);
    int modifiers = 0;
    game.beforeDamage.add([&](Damage&) { ++modifiers; }, priority::modify);
    CHECK(!game.deal({a, b, 1, 100}, [](auto&) { CHECK(false); }).hit);
    CHECK(!modifiers);
    game.beforeDamage.remove(dodge);
    CHECK(game.deal({a, b, 1, 100}).lost == 50);
    game.beforeDamage.add([](Damage& d) { d.modifier.decrease += .25; });
    CHECK(game.deal({a, b, 1, 100, DamageType::pure}).lost == 75);
    double hp = game.hero(b).hp;
    game.beforeDeath.add([](Fatal& fatal) { fatal.saveHp = 1; });
    auto saved = game.deal({a, b, 1, 1000});
    CHECK(!saved.lethal && saved.lost == hp - 1 && game.hero(b).hp == 1);
}

void deaths() {
    Battle game({mage()}, {mage()}, redFirst);
    game.hero(a).hp = game.hero(b).hp = 10;
    std::string trace;
    game.damaged.add([&](const DamageResult& hit) {
        CHECK(hit.lethal && !game.alive(hit.damage.target));
        if (hit.damage.origin == Origin::indirect) { trace += 'R'; return; }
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
    loop.damaged.add([&](const DamageResult& r) { loop.deal(r.damage); });
    try { loop.deal({a, b, 7, 1}); CHECK(false); }
    catch (const std::runtime_error& e) { CHECK(std::string_view(e.what()) == "damage depth exceeded"); }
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
        triggers();
        queue();
        turns();
        effects();
        damage();
        deaths();
        combo();
        simulate();
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
