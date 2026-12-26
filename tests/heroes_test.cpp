#include "legacy.hpp"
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
    for (auto& target : game.team(b.side).units) {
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
    rainGame.beforeDamage.add([](Damage& d) { if (d.target == b) d.cancelled = true; });
    cast(rainGame, {a, rain, Tile{b.side, 0}});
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
        hit.hero(a).ap = 100;
        hit.hero(b).hp = 1;
        cast(hit, {a, bolt, b});
        CHECK(hit.hero(a).mp == 700 + 2 * refund);
    }
}

void builds(const Tuning& t) {
    auto base = ice(t, legacy::build("00210"));
    Battle game({base}, {copper(t, {})}, redFirst);
    CHECK(game.hero(a).readyAt[game.hero(a).skillIndex(ultimate)] == 400);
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
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
