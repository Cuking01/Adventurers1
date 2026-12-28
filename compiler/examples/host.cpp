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
int query(unsigned id, int value=0) {
    __builtin_sys(id,&value,1);
    return value;
}
int first_enemy(){return query(0);}
int weakest_enemy(){return query(1);}
Action wait(){return query(2);}
Action attack(int id){return query(3,id);}
void inspect(int last,int changes){
    int values[2]={last,changes};
    __builtin_sys(4,values,2);
}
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

void require(bool ok, std::string_view message) {
    if (!ok) throw std::runtime_error(std::string(message));
}

Image makeImage(std::string_view source, unsigned level) {
    CompileOptions options;
    options.optimization = level;
    options.entry = "decide";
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
    Word answer(Phase phase, std::string_view query, Number value, std::span<Word> buffer) {
        if (script.phase() != phase || buffer.size() != 1) throw vm::RejectCall{};
        buffer[0] = Word(value);
        trace.push_back({query, value});
        return 0;
    }

    std::vector<Binding> bindings() {
        auto queryCost = [](auto) { return 4; };
        auto actionCost = [](auto) { return 1; };
        return {
            {queryCost, [this](auto b) { return answer(Phase::initialization, "first_enemy", first, b); }},
            {queryCost, [this](auto b) { return answer(Phase::decision, "weakest_enemy", weakest, b); }},
            {actionCost, [this](auto b) { return answer(Phase::decision, "wait", -1, b); }},
            {actionCost,
             [this](auto b) {
                 if (b.size() != 1 || std::bit_cast<Number>(b[0]) < 0) throw vm::RejectCall{};
                 return answer(Phase::decision, "attack", std::bit_cast<Number>(b[0]), b);
             }},
            {[](auto b) { return 1 + b.size(); },
             [this](auto b) {
                 if (b.size() != 2) throw vm::RejectCall{};
                 trace.push_back({"inspect", std::bit_cast<Number>(b[0]), std::bit_cast<Number>(b[1])});
                 return 0;
             }}};
    }

    void verify(std::initializer_list<Event> expected) {
        require(script.phase() == Phase::idle, "invocation did not finish");
        require(std::ranges::equal(trace, expected), "unexpected call sequence or tracker state");
        if (!label.empty()) {
            std::cout << "  " << label;
            for (const auto& e : trace) {
                if (e.name == "inspect")
                    std::cout << "  [last=" << e.value << " changes=" << e.changes << ']';
                else if (e.name == "wait")
                    std::cout << "  wait";
                else if (e.name == "attack")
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
        verify(
            {{"weakest_enemy", enemy}, {"inspect", last, changes}, {enemy < 0 ? "wait" : "attack", action}});
    }
};

void checkPhases(unsigned level) {
    auto badInit = makeImage(R"cpp(
        #include <test_sdk>
        void init() { weakest_enemy(); }
        Action decide() { return wait(); }
    )cpp",
                             level);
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
        for (auto level : {0u, 1u, 2u})
            run(level, quiet);
        return 0;
    } catch (const advcc::Error& error) {
        const auto& at = error.location;
        std::cerr << at.file << ':' << at.line << ':' << at.column << ": " << error.what() << '\n';
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
    }
    return 1;
}
