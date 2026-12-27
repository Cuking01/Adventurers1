// A self-contained host for the strategy in docs/cpp-script.md. No game or file access.
#include "advcc/runtime.hpp"

#include <algorithm>
#include <bit>
#include <cstdint>
#include <initializer_list>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {
using namespace advcc;
namespace vm = adventure::vm;
using ir::Type;
using vm::Word;
using Number = std::int64_t;

constexpr std::string_view sdk = R"cpp(
using Action = int;
int first_enemy();
int weakest_enemy();
Action wait();
Action attack(int id);
void inspect(int last, int changes);
)cpp";

// inspect is a test hook. It observes the script without assuming global addresses or field offsets.
constexpr std::string_view strategy = R"cpp(
#include <test_sdk>

struct Tracker {
    int last;
    int changes;

    Tracker() : last(-1), changes(0) {}

    void observe(int id) {
        if (id != last) {
            last = id;
            ++changes;
        }
    }
};

Tracker tracker;

void init() {
    inspect(tracker.last, tracker.changes);
    tracker.observe(first_enemy());
    inspect(tracker.last, tracker.changes);
}

Action decide() {
    int id = weakest_enemy();
    if (id >= 0)
        tracker.observe(id);
    inspect(tracker.last, tracker.changes);
    return id < 0 ? wait() : attack(id);
}
)cpp";

// Keep stable=false. These calls are traced and can fail the phase check.
// The optimizer may eliminate stable calls, which must be pure and infallible.
const ir::System firstEnemy{"first_enemy", {}, Type::i64};
const ir::System weakestEnemy{"weakest_enemy", {}, Type::i64};
const ir::System waitAction{"wait", {}, Type::i64};
const ir::System attackAction{"attack", {Type::i64}, Type::i64};
const ir::System inspect{"inspect", {Type::i64, Type::i64}};

void require(bool ok, std::string_view message) {
    if (!ok) throw std::runtime_error(std::string(message));
}

Image makeImage(std::string_view source, unsigned level) {
    CompileOptions options;
    options.optimization = level;
    options.entry = "decide";
    options.systems = {firstEnemy, weakestEnemy, waitAction, attackAction, inspect};
    options.include = [](auto name, auto, bool angled) -> std::optional<Source> {
        if (angled && name == "test_sdk") return Source{"test_sdk", std::string(sdk)};
        return std::nullopt;
    };
    auto script = compile({"strategy.cpp", std::string(source)}, options);
    std::stringstream bytes(std::ios::in | std::ios::out | std::ios::binary);
    writeImage(bytes, buildImage(script, level != 0));
    bytes.seekg(0);
    auto image = readImage(bytes);
    require(image.arguments.empty() && image.result == Type::i64, "expected Action decide()");
    return image;
}

struct Event {
    std::string_view name;
    Number value;
    Number changes = 0;
    bool operator==(const Event&) const = default;
};

struct Team {
    const Number first;
    std::string_view label;
    Number weakest = -1;
    std::vector<Event> trace;
    Instance script;

    // The callbacks capture this team. Instance keeps them for its entire lifetime.
    Team(const Image& image, Number initialEnemy, std::string_view name = {})
        : first(initialEnemy), label(name), script(image, {}, bindings()) {}

    // Host inputs are fixed for one invocation. Actions encode intent only:
    // a nonnegative enemy ID means attack, -1 means wait.
    bool answer(Phase phase, const ir::System& query, Number value, std::span<Word> out) {
        if (script.phase() != phase) return false;
        out[0] = Word(value);
        trace.push_back({query.name, value});
        return true;
    }

    std::vector<Binding> bindings() {
        // Each callback declares its argument count, result count and VM cost.
        return {
            {firstEnemy, {0, 1, 4, [this](auto, auto out) {
                return answer(Phase::initialization, firstEnemy, first, out);
            }}},
            {weakestEnemy, {0, 1, 4, [this](auto, auto out) {
                return answer(Phase::decision, weakestEnemy, weakest, out);
            }}},
            {waitAction, {0, 1, 1, [this](auto, auto out) {
                return answer(Phase::decision, waitAction, -1, out);
            }}},
            {attackAction, {1, 1, 1, [this](auto in, auto out) {
                auto id = std::bit_cast<Number>(in[0]);
                return id >= 0 && answer(Phase::decision, attackAction, id, out);
            }}},
            {inspect, {2, 0, 2, [this](auto in, auto) {
                trace.push_back({inspect.name, std::bit_cast<Number>(in[0]), std::bit_cast<Number>(in[1])});
                return true;
            }}},
        };
    }

    void verify(std::initializer_list<Event> expected) {
        require(script.phase() == Phase::idle, "invocation did not finish");
        require(std::ranges::equal(trace, expected), "unexpected call sequence or tracker state");
        if (!label.empty()) {
            std::cout << "  " << label;
            for (const auto& e : trace) {
                if (e.name == inspect.name)
                    std::cout << "  [last=" << e.value << " changes=" << e.changes << ']';
                else if (e.name == waitAction.name)
                    std::cout << "  wait";
                else if (e.name == attackAction.name)
                    std::cout << "  attack(" << e.value << ')';
                else
                    std::cout << "  " << e.name << '=' << e.value;
            }
            std::cout << '\n';
        }
        trace.clear();
    }

    void initialize() {
        require(script.initialize() && !script.result(), "initialization failed");
        require(script.initialize() && trace.size() == 3, "initialization was not idempotent");
        verify({{"inspect", -1, 0}, {"first_enemy", first}, {"inspect", first, first == -1 ? 0 : 1}});
    }

    void decide(Number enemy, Number last, Number changes) {
        weakest = enemy;
        require(script.run() && script.result(), "decision failed");
        Number action = std::bit_cast<Number>(*script.result());
        require(action == (enemy < 0 ? -1 : enemy), "wrong action");
        verify({{"weakest_enemy", enemy}, {"inspect", last, changes},
                {enemy < 0 ? "wait" : "attack", action}});
    }
};

void checkPhases(unsigned level) {
    auto badInit = makeImage(R"cpp(
        #include <test_sdk>
        void init() { weakest_enemy(); }
        Action decide() { return wait(); }
    )cpp", level);
    Team a(badInit, 3);
    require(a.script.initialize().fault == vm::Fault::system && a.script.run().fault == vm::Fault::system,
            "initializer must reject decision-only queries and block later decisions");

    auto badDecision = makeImage("#include <test_sdk>\nAction decide(){return first_enemy();}", level);
    Team b(badDecision, 3);
    require(b.script.initialize() && b.script.run().fault == vm::Fault::system && !b.script.result(),
            "decision must reject initialization-only queries");
}

void run(unsigned level, bool quiet) {
    auto image = makeImage(strategy, level);
    if (!quiet) std::cout << "-O" << level << "  " << image.program.code.size() << " static instructions\n";
    Team a(image, 3, quiet ? "" : "A");
    a.initialize();
    a.decide(3, 3, 1);
    a.decide(5, 5, 2);

    // Reuse the decoded image. Interleave the two instances to check isolation.
    Team b(image, 0, quiet ? "" : "B");
    b.initialize();
    b.decide(0, 0, 1);
    a.decide(-1, 5, 2);
    b.decide(7, 7, 2);
    checkPhases(level);
}
} // namespace

int main(int argc, char** argv) {
    bool quiet = argc == 2 && std::string_view(argv[1]) == "--check";
    if (!quiet && argc != 1) {
        std::cerr << "usage: advcc_host [--check]\n";
        return 2;
    }
    try {
        for (auto level : {0u, 1u, 2u}) run(level, quiet);
        return 0;
    } catch (const advcc::Error& error) {
        const auto& at = error.location;
        std::cerr << at.file << ':' << at.line << ':' << at.column << ": " << error.what() << '\n';
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
    }
    return 1;
}
