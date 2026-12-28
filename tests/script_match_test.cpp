#include "advcc/runtime.hpp"
#include "script_match.hpp"
#include "training.hpp"
#include <stdexcept>

namespace {
using namespace adventure;
using vm::Word;
void check(bool ok) {
    if (!ok) throw std::runtime_error("compiled script match failed");
}

// Observe global construction and init separately. No real game API is needed.
struct Team {
    std::vector<Word> trace;
    advcc::Instance instance;

    explicit Team(const advcc::Image& image)
        : instance(image, {},
                   {{[](auto data) { return 1 + data.size(); },
                     [this](auto data) {
                         if (data.size() != 1) throw vm::RejectCall{};
                         trace.push_back(data.front());
                         return 7;
                     }}}) {}

    ScriptTeam callbacks() {
        return {[this](const Battle&, Side) { return instance.initialize(); },
                [this](const Battle&, Side) { return ScriptDecision{instance.run(), {}}; }};
    }
};

void match(unsigned level, Side first, bool duringInit) {
    advcc::CompileOptions options;
    options.optimization = level;
    options.preamble = duringInit ? "#define FAIL_INIT 1\n" : "#define FAIL_INIT 0\n";
    auto compilation = advcc::compile({"match.cpp", R"cpp(
        unsigned note(unsigned n) { return __builtin_sys(0, &n, 1); }
        unsigned value = note(1);
        void init() {
            note(value);
            if (FAIL_INIT) __builtin_sys(99, nullptr, 0);
        }
        unsigned decide() {
            note(++value);
            if (value == 9) __builtin_sys(99, nullptr, 0);
            return value;
        }
    )cpp"},
                                      options);
    auto image = advcc::buildImage(compilation, level != 0);
    const std::vector<HeroSpec> party{training::guard()};
    Battle battle(party, party, {.first = first});
    ScriptRecord record;
    {
        Team red(image), blue(image);
        auto& a = first == Side::red ? red : blue;
        auto& b = first == Side::red ? blue : red;
        record = runScripts(battle, red.callbacks(), blue.callbacks());
        check(record.forfeit && record.forfeit->failure.fault == vm::Fault::system);
        check(record.forfeit->initialization == duringInit && record.forfeit->loser == first);
        check(record.decisions.size() == (duringInit ? 0 : 2));
        check(!a.instance.result() && a.instance.run().fault == vm::Fault::system);
        if (duringInit)
            check(a.trace == std::vector<Word>{1, 7} && b.trace.empty());
        else
            check(a.trace == std::vector<Word>{1, 7, 8, 9} && b.trace == std::vector<Word>{1, 7, 8});
    }
    Battle replay(party, party, {.first = first});
    replayScripts(replay, record);
    check(replay.tick() == battle.tick() && replay.outcome() == battle.outcome());
}
} // namespace

int main() {
    for (unsigned level : {0, 1, 2})
        for (Side first : {Side::red, Side::blue})
            for (bool duringInit : {false, true})
                match(level, first, duringInit);
}
