#include "match.hpp"
#include <cmath>
#include <fstream>
#include <iostream>
#include <set>

namespace {
using namespace adventure;
using namespace adventure::heroes;
#define CHECK(...) do { if (!(__VA_ARGS__)) throw std::runtime_error( \
    std::to_string(__LINE__) + " failed: " #__VA_ARGS__); } while (false)

void equal(const Battle& expected, const demo::Match& match) {
    const auto& actual = match.game();
    CHECK(match.finished() && actual.outcome() == expected.outcome() && actual.tick() == expected.tick());
    for (Side side : {Side::red, Side::blue}) {
        for (const auto& h : expected.team(side).units()) {
            const auto& other = actual.hero(h.id);
            CHECK(h.hp == other.hp && h.ap == other.ap && h.mp == other.mp && h.lastCast == other.lastCast);
            CHECK(match.field()[int(side)][h.id.slot].alive == expected.alive(h.id));
        }
    }
}

void simulate(const mixed::Lineup& lineup, unsigned seed) {
    Battle expected(lineup.red, lineup.blue, {.seed = seed});
    expected.run(mixed::choose, mixed::choose);
    demo::Match match(lineup,seed);
    std::set<SkillId> skills;
    int actions = 0;
    while (!match.finished()) {
        match.advance(.005f);
        if (!match.scene()) continue;
        const auto& s = *match.scene();
        const auto tick = match.game().tick();
        const float time = s.time;
        skills.insert(s.action.skill);
        ++actions;
        match.paused = true;
        match.advance(5);
        CHECK(match.scene()->time == time && match.game().tick() == tick);
        match.paused = false;
        CHECK(&match.field() == &s.paid);
        match.advance(s.impact - time + .001f);
        CHECK(&match.field() == &s.after && tick == match.game().tick());
        for (int side=0;side<2;++side) for (int i=0;i<3;++i) {
            const auto& hit = s.hits[side][i];
            const auto& unit = expected.hero({Side(side),i});
            CHECK(hit.lethal == (s.before[side][i].alive && !s.after[side][i].alive));
            const double fraction = s.paid[side][i].resources[0]-s.after[side][i].resources[0];
            CHECK(std::abs(hit.lost/unit.spec.maxHp - fraction) < 1e-6);
        }
        match.skipAction();
    }
    CHECK(actions == std::ranges::count(expected.report(), Style::action, &Line::style));
    if (seed == 1) CHECK(skills.size() == 12);
    equal(expected,match);

    demo::Match slow(lineup,seed);
    slow.speed = .25f;
    slow.advance(.4f);
    CHECK(slow.scene() && std::abs(slow.scene()->time - .1f) < 1e-6);
    slow.paused = true;
    slow.speed = .65f;
    slow.advance(1);
    CHECK(std::abs(slow.scene()->time - .1f) < 1e-6);
    slow.paused = false;
    while (!slow.finished()) slow.advance(.031f);
    equal(expected,slow);

    demo::Match fast(lineup,seed);
    fast.speed = 4;
    while (!fast.finished()) fast.advance(.031f);
    equal(expected,fast);
    demo::Match skipped(lineup,seed);
    skipped.advance(.1f);
    skipped.finish();
    equal(expected,skipped);
}
}

int main() {
    try {
        using demo::SpeedScale;
        CHECK(SpeedScale::at(-1) == .25f && SpeedScale::at(2) == 4);
        for (float x : {0.f, .125f, .25f, .5f, .75f, 1.f})
            CHECK(std::abs(SpeedScale::position(SpeedScale::at(x)) - x) < 1e-6);
        CHECK(SpeedScale::at(.25f) == .5f && SpeedScale::at(.5f) == 1 && SpeedScale::at(.75f) == 2);
        std::ifstream file("skills.txt");
        heroes::Tuning tuning(file);
        mixed::Lineup lineup(tuning);
        for (unsigned seed : {1, 2, 42, 999}) simulate(lineup, seed);
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
