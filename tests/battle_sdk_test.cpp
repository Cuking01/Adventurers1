#include "advcc/link.hpp"
#include "mixed.hpp"
#include "training.hpp"
#include "script_player.hpp"
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace {
using namespace adventure;
using namespace std::string_literals;
void check(bool ok, std::string what) {
    if (!ok) throw std::runtime_error(what);
}

advcc::Source load(std::string path) {
    std::ifstream file(path);
    if (!file) throw std::runtime_error(path);
    return {path, {std::istreambuf_iterator<char>(file), {}}};
}

advcc::Image compile(advcc::Source source, unsigned level) {
    advcc::CompileOptions options;
    options.optimization = level;
    options.include = [](std::string_view name, auto, bool) {
        return load(PROJECT_ROOT + std::string(name.starts_with("adv/") ? "/sdk/" : "/compiler/stdlib/")
                    + std::string(name));
    };
    std::array objects{advcc::compileObject(std::move(source), options)};
    std::ifstream library(NEW_ARCHIVE, std::ios::binary);
    std::array archives{advcc::readArchive(library)};
    auto compilation = advcc::link(objects, {"decide", level}, archives);
    return advcc::buildImage(compilation, level != 0, level == 0 ? 1024 : 512);
}

bool same(const std::optional<Action>& x, const std::optional<Action>& y) {
    if (!x || !y) return !x && !y;
    if (x->extra != y->extra || x->actor != y->actor || x->skill != y->skill || x->aim.index() != y->aim.index()) return false;
    if (auto* unit = std::get_if<UnitId>(&x->aim)) return *unit == std::get<UnitId>(y->aim);
    if (auto* tile = std::get_if<Tile>(&x->aim)) {
        auto other = std::get<Tile>(y->aim);
        return tile->side == other.side && tile->slot == other.slot;
    }
    return true;
}

void compare(const advcc::Image& image, mixed::Lineup lineup, Options options) {
    Battle native(lineup.red, lineup.blue, options), scripted(lineup.red, lineup.blue, options);
    ScriptPlayer red(scripted, Side::red, image), blue(scripted, Side::blue, image);
    auto record = runScripts(scripted, red.callbacks(), blue.callbacks());
    if (record.forfeit) {
        const auto& loss = *record.forfeit;
        throw std::runtime_error("fault " + std::to_string(int(loss.failure.fault)) + " at tick " +
                                 std::to_string(loss.tick) + " pc " + std::to_string(loss.failure.pc));
    }
    std::size_t step = 0;
    while (native.outcome() == Outcome::running) {
        std::optional<Action> expected;
        native.step([&](const Battle& b, Side s) { return expected = mixed::choose(b, s); });
        check(step < record.decisions.size(), "early script end");
        if (!same(expected, record.decisions[step])) {
            const auto& actual = record.decisions[step];
            throw std::runtime_error("decision " + std::to_string(step) + " expected " +
                std::to_string(expected ? expected->skill : 0) + " got " + std::to_string(actual ? actual->skill : 0));
        }
        ++step;
    }
    check(step == record.decisions.size() && native.outcome() == record.outcome, "outcome mismatch");
    Battle replay(lineup.red, lineup.blue, options);
    replayScripts(replay, record);
    for (Side side : {Side::red, Side::blue}) {
        for (auto& h : native.team(side).units()) {
            for (auto* battle : {&replay, &scripted}) {
                auto& other = battle->hero(h.id);
                check(other.hp == h.hp && other.mp == h.mp && other.ap == h.ap &&
                      other.lastCast == h.lastCast, "final state mismatch");
            }
        }
    }
    std::cout << "seed " << options.seed.str() << ", " << step << " decisions\n";
}

void arbitration(unsigned level) {
    const auto image = compile({"team.cpp", R"cpp(
        #include <adv/team.hpp>
        unsigned trace;
        game::Proposal choose(game::Hero me) {
            trace = trace * 10 + me.id() + 1;
            if (me.id() == 1) return {};
            game::Action a{me.id(), 0x89, game::enemy};
            return game::propose(a, me.id() == 0 ? 0 : 2);
        }
        void decide() {
            game::Team team{{{choose, 0}, {choose, 1}, {choose, 4}, {choose, 2}, {choose, 3}}};
            auto p = team.select();
            if (trace != 12345 || !p.present || p.action.actor != 3) __adv_trap(25);
            if (p.action.cast() != game::SysStatus::Success) __adv_trap(26);
        }
    )cpp"}, level);
    const std::vector<HeroSpec> party(5, training::guard());
    Battle battle(party, party, {.first = Side::red, .limit = 1});
    ScriptPlayer red(battle, Side::red, image), blue(battle, Side::blue, image);
    auto record = runScripts(battle, red.callbacks(), blue.callbacks());
    check(!record.forfeit && record.decisions.size() == 1 &&
          same(record.decisions[0], Action{{Side::red, 3}, 0x1102, UnitId{Side::blue, 0}}), "arbitration");
}

struct ParameterHero final : Hero {
    explicit ParameterHero(HeroContext c) : Hero(c) {}
    void adjustCost(const Action& action, CostModifiers& cost) const override {
        cost.ap.add = action.extra.at(0);
    }
    void cast(const Action& action) override {
        battle().restoreMp(id, action.extra.at(4));
    }
};

void parameters(const advcc::Image& image) {
    auto spec = training::guard();
    spec.create = makeHero<ParameterHero>;
    spec.skills[1].acceptExtra = [](std::span<const std::uint64_t> words) {
        return words.size() >= 5 && words.size() <= 12 && words.front() < 10 && words.back() <= 50;
    };
    spec.initialMp = 0;
    const Options options{.first = Side::red, .limit = 1};
    Battle battle({spec}, {spec}, options);
    ScriptPlayer red(battle, Side::red, image), blue(battle, Side::blue, image);
    auto record = runScripts(battle, red.callbacks(), blue.callbacks());
    if (record.forfeit) throw std::runtime_error("multi-parameter script fault " +
        std::to_string(int(record.forfeit->failure.fault)) + " trap " + std::to_string(record.forfeit->failure.trapCode));
    check(record.decisions.size() == 1 &&
          same(record.decisions[0], Action{{Side::red, 0}, 0x1102, UnitId{Side::blue, 0}, {4, 8, 15, 16, 23}}),
          "multi-parameter decision mismatch");
    Battle replay({spec}, {spec}, options);
    replayScripts(replay, record);
    for (auto* state : {&battle, &replay}) {
        const auto& h = state->hero({Side::red, 0});
        check(h.ap == 71 && h.mp == 23, "multi-parameter settlement");
    }
}

void submission(const mixed::Lineup& lineup, bool fault) {
    const auto image = compile({"lifecycle.cpp", R"cpp(
        #include <adv/battle.hpp>
        #include <adv/hero.hpp>
        bool ok;
        void init() {
            game::Skill s{0, 0x809};
            ok = s.cast(game::enemy) == game::SysStatus::InvalidPhase;
        }
        void decide() {
            if (!ok) __adv_trap(17);
            game::Skill s{0, 0x809};
            if (s.cast(0) != game::SysStatus::IllegalAction) __adv_trap(17);
            unsigned d[3] = {0, 0x809, game::enemy};
            if (__builtin_sys(game::sys::submit, d, 3)) __adv_trap(17);
            d[2] = game::enemy + 1;
            if (s.cast(d[2]) != game::SysStatus::AlreadySubmitted) __adv_trap(17);
            if (!s.canCast(game::enemy).value()) __adv_trap(17);
    )cpp"s + (fault ? " __builtin_sys(65535, nullptr, 0);" : "") + "}"}, 2);
    Battle battle(lineup.red, lineup.blue, {.first = Side::red, .limit = 1});
    battle.hero({Side::red, 0}).ap = 150;
    ScriptPlayer red(battle, Side::red, image), blue(battle, Side::blue, image);
    auto record = runScripts(battle, red.callbacks(), blue.callbacks());
    if (fault) {
        check(record.forfeit && record.forfeit->failure.fault == vm::Fault::system &&
              record.decisions.empty() && !battle.hero({Side::red, 0}).lastCast[0], "post-submit fault");
    } else {
        check(!record.forfeit && record.decisions.size() == 1 &&
              same(record.decisions[0], Action{{Side::red, 0}, heroes::sword, UnitId{Side::blue, 0}}), "submission");
    }
}
}

int main(int argc, char** argv) {
    std::ifstream file(PROJECT_ROOT "/core/heroes/skills.txt");
    heroes::Tuning tuning(file);
    mixed::Lineup lineup(tuning);
    if (argc > 1) {
        std::ifstream stream(argv[1], std::ios::binary);
        auto image = advcc::readImage(stream);
        if (argc == 3 && std::string_view(argv[2]) == "parameters") { parameters(image); return 0; }
        compare(image, lineup, {.seed = 1, .first = Side::red});
        compare(image, lineup, {.seed = 42, .first = Side::blue});
        lineup.red.pop_back();
        compare(image, lineup, {.seed = 1337});
        return 0;
    }
    submission(lineup, false);
    submission(lineup, true);
    for (unsigned level : {0, 1, 2}) {
        arbitration(level);
        parameters(compile(load(PROJECT_ROOT "/tests/multi_action.adv.cpp"), level));
        auto image = compile(load(PROJECT_ROOT "/sdk/examples/mixed.cpp"), level);
        compare(image, lineup, {.seed = 1, .first = Side::red});
        if (level != 2) continue;
        compare(image, lineup, {.seed = 42, .first = Side::blue});
        lineup.red.pop_back();
        compare(image, lineup, {.seed = 1337});
    }
}
