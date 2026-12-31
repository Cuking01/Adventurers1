// Measure real, persistent strategy instances. Only the red side is measured.
// The blue side always uses the same native policy, even when measuring TS GC.
#include "script_player.hpp"
#include "mixed.hpp"
#include "opcodes.hpp"
#include "../tests/parameter_guard.hpp"
#ifdef ADV_VM_TRACE
#include "trace.hpp"
#endif

#include <algorithm>
#include <charconv>
#include <chrono>
#include <ctime>
#include <fstream>
#include <iostream>
#include <map>
#include <numeric>
#include <stdexcept>
#include <utility>

namespace {
using namespace adventure;
using vm::Index;
using vm::Word;

struct Settings {
    std::string scenario, image, skills = "skills.txt", events;
    Options battle{.first = Side::red, .record = false};
    vm::Options machine;
    unsigned repeats = 1;
    bool endurance = false, pc = false;
};

Settings parse(int argc, char** argv) {
    if (argc < 3) throw std::invalid_argument(
        "strategy_bench SCENARIO IMAGE [--skills FILE] [--seed N] [--first red|blue] [--repeat N] "
        "[--budget N] [--words N] [--events FILE] [--endurance] [--pc]");
    Settings args;
    args.scenario = argv[1];
    args.image = argv[2];
    for (int i = 3; i < argc; ++i) {
        std::string_view flag(argv[i]);
        auto value = [&]() -> std::string_view {
            if (++i >= argc) throw std::invalid_argument("missing option value");
            return argv[i];
        };
        auto number = [&] {
            auto text = value();
            unsigned n = 0;
            auto end = text.data() + text.size();
            auto [ptr, error] = std::from_chars(text.data(), end, n);
            if (ptr != end || error != std::errc{} || !n) throw std::invalid_argument("expected positive integer");
            return n;
        };
        if (flag == "--skills") args.skills = value();
        else if (flag == "--seed") args.battle.seed = Seed::parse(value());
        else if (flag == "--first") {
            auto side = value();
            if (side != "red" && side != "blue") throw std::invalid_argument("expected red or blue");
            args.battle.first = side == "red" ? Side::red : Side::blue;
        } else if (flag == "--repeat") args.repeats = number();
        else if (flag == "--budget") args.machine.budget = number();
        else if (flag == "--words") args.machine.words = number();
        else if (flag == "--events") args.events = value();
        else if (flag == "--endurance") args.endurance = true;
        else if (flag == "--pc") args.pc = true;
        else throw std::invalid_argument("unknown option " + std::string(flag));
    }
    return args;
}

mixed::Lineup lineup(Settings& args) {
    std::ifstream input(args.skills);
    if (!input) throw std::runtime_error("cannot open skills table");
    mixed::Lineup party{heroes::Tuning(input)};
    auto& scenario = args.scenario;
    if (scenario == "multi" || scenario == "arbitration") {
        if (args.battle.first != Side::red || args.endurance)
            throw std::invalid_argument("single-decision fixture needs red first, no endurance");
        args.battle.limit = 1;
        if (scenario == "multi") party.red = {training::parameterGuard()};
        else party.red.assign(5, training::guard());
        party.blue = party.red;
    } else if (scenario == "five") {
        for (auto* side : {&party.red, &party.blue}) {
            side->push_back(side->at(0));
            side->push_back(side->at(1));
        }
    } else if (scenario != "three") {
        const auto id = scenario == "ice" ? heroes::iceId : scenario == "copper" ? heroes::copperId
            : scenario == "sunshine" ? heroes::sunshineId : 0;
        if (!id) throw std::invalid_argument("unknown scenario " + scenario);
        for (auto* side : {&party.red, &party.blue})
            std::erase_if(*side, [=](auto& h) { return h.type != id; });
    }
    if (args.endurance) {
        // Keep all five slots live for 100 s without changing the scheduler or healing rules.
        for (auto* side : {&party.red, &party.blue})
            for (auto& h : *side) h.maxHp = 1'000'000;
    }
    return party;
}

void action(std::ostream& out, const std::optional<Action>& a) {
    if (!a) {
        out << " wait";
        return;
    }
    out << ' ' << int(a->actor.side) << ' ' << a->actor.slot << ' ' << a->skill << ' ' << a->aim.index();
    std::visit([&](auto target) {
        if constexpr (!std::is_same_v<decltype(target), std::monostate>)
            out << ' ' << int(target.side) << ' ' << target.slot;
    }, a->aim);
    for (auto p : a->extra) out << ' ' << p;
}

struct Distribution {
    std::vector<Word> samples;
    Word sum = 0;
    void add(Word n) { samples.push_back(n); sum += n; }
    void print(std::string_view key) {
        if (samples.empty()) return;
        std::sort(samples.begin(), samples.end());
        auto percentile = [&](unsigned p) { return samples[(p * samples.size() - 1) / 100]; };
        std::cout << key << ' ' << samples.size() << ' ' << sum << ' ' << percentile(50) << ' '
                  << percentile(95) << ' ' << samples.back() << '\n';
    }
};

#ifdef ADV_VM_TRACE
struct Counters : vm::Trace {
    std::vector<Word> hits, calls;
    std::map<Word, Word> systems;
    std::size_t sweep;
    Word executed = 0, sysCount = 0, fees = 0;
    Index depth = 0, stack = 0;
    std::ostream* events;

    Counters(const advcc::Image& image, std::ostream* events)
        : hits(image.program.code.size()), calls(image.program.functions.size()),
          sweep(std::find(image.names.begin(), image.names.end(), "$anonymous::sweep") - image.names.begin()),
          events(events) {}

    // Classify an entire invocation by an actual visit to the bundled GC's
    // sweep routine. Disabling statistics leaves timing entirely uninstrumented.
    Word collections() const { return sweep < calls.size() ? calls[sweep] : 0; }

    void enter(Index id, Index frames, Index words) override {
        ++calls[id];
        depth = std::max(depth, frames);
        stack = std::max(stack, words);
    }
    void step(Index pc) override { ++hits[pc]; ++executed; }
    void beforeSystem(Word op, Word fee, std::span<const Word> data) override {
        ++systems[op];
        ++sysCount;
        fees += fee;
        if (!events) return;
        *events << "sys " << op;
        for (Word v : data) *events << ' ' << v;
    }
    void afterSystem(Word result, std::span<const Word> data) override {
        if (!events) return;
        *events << " -> " << result;
        for (Word v : data) *events << ' ' << v;
        *events << '\n';
    }
    void print(const advcc::Image& image, bool showPC) const {
        const auto& p = image.program;
        std::map<std::string_view, Word> opcodes;
        std::cout << "depth " << depth << "\nstack " << stack << '\n';
        for (std::size_t i = 0; i < calls.size(); ++i) {
            auto end = i + 1 < calls.size() ? p.functions[i+1].entry : p.code.size();
            Word count = 0;
            for (Index pc = p.functions[i].entry; pc < end; ++pc) {
                count += hits[pc];
                auto op = vm::signature(p.code[pc].op).name;
                opcodes[op] += hits[pc];
                if (showPC) std::cout << "pc " << pc << ' ' << hits[pc] << ' ' << op << '\n';
            }
            std::cout << "function " << i << ' ' << p.functions[i].slots << ' ' << calls[i] << ' '
                      << count << ' ' << image.names[i] << '\n';
        }
        for (auto [op,n] : opcodes) std::cout << "opcode " << op << ' ' << n << '\n';
        for (auto [op,n] : systems) std::cout << "sys " << op << ' ' << n << '\n';
    }
};
#else
Word now() {
#ifdef CLOCK_THREAD_CPUTIME_ID
    timespec time{};
    if (clock_gettime(CLOCK_THREAD_CPUTIME_ID, &time)) throw std::runtime_error("thread clock");
    return Word(time.tv_sec) * 1'000'000'000 + time.tv_nsec;
#else
    return std::chrono::duration_cast<std::chrono::nanoseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
#endif
}
#endif

// Capture initialization separately. A charged SYS replaces (rather than adds
// to) the normal one-unit instruction charge.
struct Phase {
    Distribution cost;
#ifdef ADV_VM_TRACE
    Distribution instructions, extra;
    Counters& stats;
    Distribution withSweep{}, withoutSweep{};
#else
    Distribution elapsed;
#endif
    template<class Fn>
    auto run(Index budget, Fn invoke) {
#ifdef ADV_VM_TRACE
        auto executed = stats.executed, fees = stats.fees, calls = stats.sysCount;
        auto collections = stats.collections();
        struct Active {
            vm::Trace* prev;
            ~Active() { vm::Trace::current = prev; }
        } active{std::exchange(vm::Trace::current, &stats)};
#else
        auto begin = now();
#endif
        auto result = invoke();
#ifndef ADV_VM_TRACE
        elapsed.add(now() - begin);
#endif
        const auto& status = [&]() -> const vm::Result& {
            if constexpr (std::is_same_v<decltype(result), vm::Result>) return result;
            else return result.result;
        }();
        cost.add(budget - status.remaining);
#ifdef ADV_VM_TRACE
        instructions.add(stats.executed - executed);
        extra.add(stats.fees - fees - (stats.sysCount - calls));
        (collections == stats.collections() ? withoutSweep : withSweep).add(cost.samples.back());
        if (status && instructions.samples.back() + extra.samples.back() != cost.samples.back())
            throw std::runtime_error("inconsistent VM accounting");
#endif
        return result;
    }
    void print(std::string name) {
        cost.print(name+"_cost");
#ifdef ADV_VM_TRACE
        instructions.print(name+"_instructions");
        extra.print(name+"_sys_extra");
        if (!withSweep.samples.empty()) {
            withSweep.print(name+"_with_sweep");
            withoutSweep.print(name+"_without_sweep");
        }
#else
        elapsed.print(name+"_ns");
#endif
    }
};

int run(Settings args) {
    auto party = lineup(args);
    std::ifstream binary(args.image, std::ios::binary);
    if (!binary) throw std::runtime_error("cannot open script");
    auto image = advcc::readImage(binary, args.machine);
    std::ofstream file;
    if (!args.events.empty()) {
        file.exceptions(std::ios::failbit | std::ios::badbit);
        file.open(args.events, std::ios::binary);
    }
    auto& p = image.program;
    std::cout << "size " << p.code.size() << "\nglobals " << p.globals.size()
              << "\ncapacity " << vm::stackCapacity(p, args.machine) << '\n';
#ifdef ADV_VM_TRACE
    Counters stats(image, file.is_open() ? &file : nullptr);
    Phase init{{}, {}, {}, stats}, decision{{}, {}, {}, stats};
#else
    if (args.pc) throw std::invalid_argument("--pc requires ADVENTURERS_VM_TRACE");
    Phase init, decision;
#endif
    for (unsigned repeat = 0; repeat < args.repeats; ++repeat) {
        Battle battle(party.red, party.blue, args.battle);
        ScriptPlayer player(battle, Side::red, image, args.machine);
        auto red = player.callbacks();
        ScriptTeam measured{
            [&](const Battle& b, Side side) {
                if (file.is_open()) file << "init " << repeat << '\n';
                return init.run(args.machine.budget, [&] { return red.initialize(b, side); });
            },
            [&](const Battle& b, Side side) {
                if (file.is_open()) file << "tick " << b.tick() << '\n';
                return decision.run(args.machine.budget, [&] { return red.decide(b, side); });
            }
        };
        ScriptTeam blue{[](const Battle&, Side) { return vm::Result{}; }, [](const Battle& b, Side side) {
            return ScriptDecision{{}, mixed::choose(b, side)};
        }};
        auto record = runScripts(battle, measured, blue);
        if (record.forfeit) {
            auto& loss = *record.forfeit;
            std::cerr << "fault=" << int(loss.failure.fault) << " pc=" << loss.failure.pc
                      << " tick=" << loss.tick << " trap=" << loss.failure.trapCode << '\n';
            return 2;
        }
        if (file.is_open()) {
            for (std::size_t i=0; i<record.decisions.size(); ++i) {
                file << "action " << i;
                action(file, record.decisions[i]);
                file << '\n';
            }
            for (auto side : {Side::red,Side::blue})
                for (auto& h : battle.team(side).units())
                    file << "state " << int(side) << ' ' << h.id.slot << ' ' << std::bit_cast<Word>(h.hp)
                         << ' ' << std::bit_cast<Word>(h.mp) << ' ' << std::bit_cast<Word>(h.ap) << '\n';
            file << "end " << int(record.outcome) << '\n';
        }
        if (!repeat) std::cout << "ticks " << battle.tick() << "\noutcome " << int(record.outcome) << '\n';
    }
    if (file.is_open()) file.close();
    init.print("init");
    decision.print("decision");
#ifdef ADV_VM_TRACE
    stats.print(image, args.pc);
#endif
    return 0;
}
} // namespace

int main(int argc, char** argv) try {
    return run(parse(argc, argv));
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
