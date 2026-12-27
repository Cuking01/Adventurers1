#include "legacy.hpp"
#include "heroes/copper.hpp"
#include "heroes/ice.hpp"
#include "heroes/sunshine_ice.hpp"
#include <cmath>
#include <fstream>
#include <iostream>
#include <sstream>

namespace {
using namespace adventure;
using namespace adventure::heroes;
constexpr UnitId a{Side::red, 0}, b{Side::blue, 0}, c{Side::blue, 1};
constexpr Options redFirst{.first = Side::red};
#define CHECK(...) do { if (!(__VA_ARGS__)) throw std::runtime_error( \
    std::to_string(__LINE__) + " failed: " #__VA_ARGS__); } while (false)

void cast(Battle& game, Action a) {
    CHECK(game.rejection(game.active(), a).empty());
    game.step([&](const Battle&, Side) { return a; });
}

void warrior(const Tuning& t) {
    auto w = copper(t, legacy::build("00012"));
    auto i = ice(t, legacy::build("00012"));
    Battle game({w}, {i, i, i, i}, redFirst);
    auto& hero = game.hero(a);
    CHECK(dynamic_cast<Copper*>(&hero) && dynamic_cast<IceStick*>(&game.hero(b)));
    CHECK(hero.spec.skills[hero.skillIndex(taunt)].rank == 1);
    CHECK(hero.spec.skills[hero.skillIndex(gale)].rank == 2);
    CHECK(hero.spec.type == 0x101 && hero.spec.maxAp == 200);
    CHECK(!game.rejection(a.side, {a, taunt, b}).empty());
    game.step([](auto& b, Side side) { return legacy::choose(b, side); });
    CHECK(hero.effects.has(Kind::taunt) && hero.ap == 5);
    CHECK(hero.lastCast[hero.skillIndex(taunt)] == 0);
    CHECK(game.deal({b, a, 0, 100, DamageType::pure}).lost == 100);
    CHECK(game.deal({b, a, 0, 100, DamageType::pure, Origin::indirect}).lost == 97);
    CHECK(hero.effects.find(Kind::fortitude, a)->stacks == 1);
    for (int k = 0; k < 8; ++k) game.deal({b, a, 0, 1});
    CHECK(hero.effects.find(Kind::fortitude, a)->stacks == 5);
    CHECK(!hero.effects.purge(Sign::positive, Strength::medium, {Kind::fortitude}));
    while (game.tick() < 120) game.step({});
    CHECK(hero.ap == 200);
    game.step([](auto& b, Side side) { return legacy::choose(b, side); });
    CHECK(!hero.effects.has(Kind::fortitude) && !hero.effects.has(Kind::taunt));
    CHECK(hero.lastCast[hero.skillIndex(gale)] == 120);
    CHECK(game.hero(b).hp < i.maxHp && game.hero(b).hp == game.hero(c).hp);
    CHECK(game.hero({b.side, 3}).hp == i.maxHp);

    Battle armor({w, w}, {i}, redFirst);
    armor.hero(a).ap = 120;
    cast(armor, {a, charge, b});
    CHECK(std::abs(armor.hero(b).hp - (i.maxHp - 280 / 1.30)) < epsilon);
    CHECK(std::abs(armor.hero(b).stat(Stat::armor) - 30 * .8) < epsilon);
    armor.step({});
    UnitId ally{Side::red, 1};
    armor.hero(ally).ap = 120;
    cast(armor, {ally, charge, b});
    CHECK(std::abs(armor.hero(b).stat(Stat::armor) - 30 * .8 * .8) < epsilon);
    while (armor.tick() <= 120) armor.step({});
    CHECK(!armor.hero(b).effects.find(Kind::armorBreak, a));
    CHECK(armor.hero(b).effects.find(Kind::armorBreak, ally));
}

void frost(const Tuning& t) {
    auto w = copper(t, {});
    auto i = ice(t, legacy::build("00012"));
    Battle game({i, i}, {w, w, w, w}, redFirst);
    auto& caster = game.hero(a);
    caster.ap = 150;
    cast(game, {a, ultimate, std::monostate{}});
    CHECK(caster.mp == 200 && caster.ap == 80);
    for (auto& target : game.team(b.side).units()) {
        CHECK(target.effects.has(Kind::stun));
        CHECK(target.effects.find(Kind::chill, a)->stacks == 2);
        CHECK(std::abs(target.stat(Stat::agility) - 70 * .98) < epsilon);
    }
    game.step({});
    auto other = UnitId{a.side, 1};
    game.hero(other).ap = 150;
    CHECK(legacy::choose(game, a.side)->skill != ultimate);
    while (game.tick() < 32) game.step({});
    game.step([](auto& b, Side side) { return legacy::choose(b, side); });
    CHECK(game.hero(other).lastCast[game.hero(other).skillIndex(ultimate)] == 32);
    CHECK(game.hero(b).effects.find(Kind::chill, other)->stacks == 2);
    CHECK(std::abs(game.hero(b).stat(Stat::agility) - 70 * .98 * .98) < epsilon);

    Battle duel({i}, {w}, redFirst);
    duel.hero(a).ap = 50;
    CHECK(!legacy::choose(duel, a.side));
    CHECK(legacy::choose(duel, a.side, true)->skill == bolt);

    Battle end({i, i}, {w}, redFirst);
    end.hero(a).ap = 100;
    end.hero(b).hp = 1;
    end.hero(b).effects.add({Kind::chill, a, 12, rain, Sign::negative, Strength::medium, 3});
    end.hero(b).effects.add({Kind::chill, other, 12, bolt, Sign::negative, Strength::medium, 9});
    cast(end, {a, bolt, b});
    CHECK(end.outcome() == Outcome::red);
    CHECK(end.hero(a).mp == 1000 - 300 + 5 * 20 && end.hero(other).mp == 1180);

    Battle rainGame({i}, {w, w, w, w}, redFirst);
    rainGame.hero(a).ap = 100;
    rainGame.deal({a, c, 0, 5000});
    rainGame.hero(b).beforeDamage.add([](Damage& d) { d.cancelled = true; });
    int built = 0, landed = 0;
    rainGame.hero(a).buildDamage.add([&](DamageBuild& build) {
        CHECK(build.damage.skill == rain && build.damage.area && !build.damage.basic);
        ++built;
        build.addition.add([&](const DamageResult& hit) {
            CHECK(rainGame.hero(hit.damage.target).effects.has(Kind::chill));
            ++landed;
        }, priority::finish);
    });
    cast(rainGame, {a, rain, Tile{b.side, 0}});
    CHECK(built == 2 && landed == 1);
    CHECK(!rainGame.hero(b).effects.has(Kind::chill));
    CHECK(rainGame.hero({b.side, 2}).effects.has(Kind::chill));
    CHECK(rainGame.hero({b.side, 3}).hp == w.maxHp);
    CHECK(rainGame.hero(a).mp == 640);
}

void resources(const Tuning& t) {
    auto mage = ice(t, {});
    auto tank = copper(t, {});
    Battle game({mage}, {tank}, redFirst);
    auto& m = game.hero(a);
    auto& w = game.hero(b);
    CHECK(m.mp == 1000 && m.spec.maxMp == 2000);
    CHECK(w.mp == 100 && w.spec.maxMp == 100);
    w.mp = 50;
    for (int n = 0; n < 42; ++n) game.step({});
    CHECK(std::abs(m.mp - 1021) < epsilon && w.mp == 50);
    CHECK(game.restoreMp(b, 80) == 50 && w.mp == 100);
    m.mp = 1999;
    game.step({});
    CHECK(m.mp == 2000 && game.restoreMp(a, 20) == 0);
    mage.initialMp = 2001;
    try { Battle invalid({mage}, {tank}); CHECK(false); }
    catch (const std::invalid_argument&) {}

    for (auto [ranks, refund] : {std::pair{"00000", 20}, {"10000", 25}, {"20000", 40}}) {
        Battle hit({ice(t, legacy::build(ranks))}, {tank}, redFirst);
        CHECK(hit.hero(a).spec.passiveRank == ranks[0] - '0');
        hit.hero(a).ap = 100;
        hit.hero(b).hp = 1;
        cast(hit, {a, bolt, b});
        CHECK(hit.hero(a).mp == 700 + 2 * refund);
    }
}

void advanceTo(Battle& game, Tick tick) {
    while (game.tick() < tick) CHECK(game.step({}) == Outcome::running);
}

void stealth(const Tuning& t) {
    auto hunter = sunshine(t, legacy::build("00012"));
    Battle game({hunter}, {ice(t, {})}, redFirst);
    auto& h = dynamic_cast<SunshineIce&>(game.hero(a));
    CHECK(h.spec.type == 0x103 && h.spec.maxAp == 192 && h.ap == 60);
    auto& e = h.effects;
    e.add({Kind::stun, b, 100, 0, Sign::negative, Strength::strong});
    e.add({Kind::silence, b, 100});
    e.add({Kind::wound, b, 100});
    const Action hide{a, conceal, std::monostate{}};
    h.ap = 0;
    CHECK(game.rejection(a.side, hide) == "资源不足" && e.has(Kind::stun));
    h.ap = 60;
    cast(game, hide);
    CHECK(e.has(Kind::stealth) && !e.has(Kind::stun) && !e.has(Kind::silence) && e.has(Kind::wound));
    CHECK(!game.canTarget(b, a));
    advanceTo(game, 40);
    e.add({Kind::stealth, b, 160});
    advanceTo(game, 100);
    CHECK(h.potential() == 25 && h.consumedPotential() == 0);
    CHECK(e.purge(Sign::positive, Strength::strong, {Kind::stealth}) == 1);
    advanceTo(game, 120);
    CHECK(h.potential() == 25);
    e.add({Kind::stealth, a, 180});
    advanceTo(game, 160);
    CHECK(h.potential() == 35);
    game.hero(b).beforeDamage.add([](Damage& hit) {
        CHECK(hit.basic && hit.penetration == 18);
    });
    cast(game, {a, dagger, b});
    CHECK(h.potential() == 10 && h.consumedPotential() == 30 && !e.has(Kind::stealth));
    CHECK(h.ap == h.spec.maxAp - 100 + 6);

    Battle dodge({hunter}, {ice(t, {})}, redFirst);
    auto& attacker = dynamic_cast<SunshineIce&>(dodge.hero(a));
    dodge.hero(b).beforeDamage.add([](Damage& hit) { hit.cancelled = true; });
    cast(dodge, hide);
    advanceTo(dodge, 60);
    cast(dodge, {a, dagger, b});
    CHECK(attacker.potential() == 0 && attacker.consumedPotential() == 15);
    CHECK(!attacker.effects.has(Kind::stealth));

    Battle expires({hunter}, {ice(t, {})}, redFirst);
    auto& idle = dynamic_cast<SunshineIce&>(expires.hero(a));
    idle.effects.add({Kind::stun, b, 120, 0, Sign::negative, Strength::undispellable});
    cast(expires, hide);
    CHECK(idle.effects.has(Kind::stun));
    advanceTo(expires, 94);
    CHECK(!idle.effects.has(Kind::stealth) && idle.potential() == 23);

}

void pursuit(const Tuning& t) {
    auto spec = sunshine(t, legacy::build("10002"));
    auto enemy = copper(t, {});
    constexpr UnitId ally{Side::red, 1};
    Battle game({spec, spec}, {enemy, enemy, enemy}, redFirst);
    auto& h = dynamic_cast<SunshineIce&>(game.hero(a));
    const Action mark{a, hunt, c};
    CHECK(game.rejection(a.side, mark) == "累计消耗潜能不足");
    game.hero(b).effects.add({Kind::taunt, b, 500});
    cast(game, {a, conceal, std::monostate{}});
    advanceTo(game, 52);
    CHECK(game.rejection(a.side, {a, dagger, c}) == "目标不可选");
    const Action strike{a, assassinate, c};
    auto& victim = game.hero(c);
    const auto hide = victim.effects.add({Kind::stealth, c, 100});
    CHECK(game.rejection(a.side, strike) == "目标不可选");
    victim.effects.remove(hide);
    double penetration = 0;
    victim.beforeDamage.add([&](Damage& d) { penetration = d.penetration; });
    cast(game, strike);
    CHECK(std::abs(h.consumedPotential() - 15.6) < epsilon);
    CHECK(std::abs(penetration - 9.36) < epsilon);
    CHECK(std::abs(h.remainingCooldown(assassinate) - (4 - .624 - .025)) < epsilon);
    advanceTo(game, 54);
    cast(game, mark);
    CHECK(h.prey() == c);
    h.ap = h.spec.maxAp;
    h.reduceCooldown(hunt, 20);
    CHECK(game.rejection(a.side, {a, hunt, b}) == "猎物尚未阵亡");
    CHECK(game.rejection(a.side, {a, dagger, c}).empty());
    CHECK(game.rejection(a.side, {a, dagger, UnitId{Side::blue, 2}}) == "目标不可选");
    CHECK(!game.canTarget(ally, c));
    advanceTo(game, 56);
    h.effects.add({Kind::stealth, a, 120});
    advanceTo(game, 76);
    cast(game, {a, dagger, c});
    CHECK(std::abs(penetration - (12 + 6 * .6)) < epsilon);
    CHECK(h.potential() == 5 && h.consumedPotential() > 15);
    const auto save = victim.beforeDeath.add([](Fatal& f) { f.saveHp = 1; });
    CHECK(!game.deal({ally, c, 1, 5000, DamageType::pure}).lethal);
    CHECK(h.prey() == c);
    victim.beforeDeath.remove(save);
    const double cd = h.remainingCooldown(conceal);
    const double ap = h.ap;
    bool notified = false;
    game.died.add([&](UnitId target) {
        CHECK(target == c && !h.prey());
        CHECK(std::abs(h.ap - ap - 35) < epsilon);
        CHECK(std::abs(h.remainingCooldown(conceal) - cd * .65) < epsilon);
        notified = true;
    });
    game.deal({ally, c, 1, 2, DamageType::pure});
    CHECK(!notified && h.prey() == c);
    game.step({});
    CHECK(notified && game.rejection(a.side, {a, hunt, b}).empty());
}

void huntRewards(const Tuning& t) {
    for (bool mutual : {false, true}) {
        Battle game({sunshine(t, legacy::build("10002"))}, {ice(t, {}), ice(t, {})}, redFirst);
        auto& h = dynamic_cast<SunshineIce&>(game.hero(a));
        cast(game, {a, conceal, std::monostate{}});
        advanceTo(game, 60);
        cast(game, {a, assassinate, b});
        advanceTo(game, 62);
        cast(game, {a, hunt, b});
        auto cd = h.remainingCooldown(hunt);
        auto ap = h.ap;
        game.deal({a, b, 1, 9999});
        if (mutual) game.deal({b, a, 1, 9999});
        game.step({});
        CHECK(!h.prey());
        CHECK(std::abs(h.ap - ap - (mutual ? 0 : 35)) < epsilon);
        CHECK(std::abs(h.remainingCooldown(hunt) - (cd - (mutual ? 0 : 10) -
            (mutual ? 0 : .025))) < epsilon);
    }
}

void builds(const Tuning& t) {
    auto base = ice(t, legacy::build("00210"));
    Battle game({base}, {copper(t, {})}, redFirst);
    CHECK(game.hero(a).remainingCooldown(ultimate) == 10);
    CHECK(base.skills[1].ap == 40);
    try { legacy::build("00022"); CHECK(false); } catch (const std::invalid_argument&) {}
    try { legacy::build("03000"); CHECK(false); } catch (const std::invalid_argument&) {}
    std::istringstream invalid("cost 0 1 2\ncost 1 2 3");
    try { Tuning duplicate(invalid); CHECK(false); } catch (const std::invalid_argument&) {}
}
} // namespace

int main() {
    try {
        std::ifstream file("skills.txt");
        heroes::Tuning tuning(file);
        resources(tuning);
        builds(tuning);
        warrior(tuning);
        frost(tuning);
        stealth(tuning);
        pursuit(tuning);
        huntRewards(tuning);
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
