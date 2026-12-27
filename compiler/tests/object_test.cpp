#include "advcc/link.hpp"
#include "advcc/runtime.hpp"

#include <array>
#include <iostream>
#include <sstream>
#include <stdexcept>

using namespace advcc;

namespace {
#define CHECK(expr)                                                                                          \
    do {                                                                                                     \
        if (!(expr)) throw std::runtime_error(std::string("line ") + std::to_string(__LINE__) + ": " #expr); \
    } while (false)

template <class F> void rejects(F action, std::string_view message = {}) {
    try {
        action();
    } catch (const Error& error) {
        if (std::string_view(error.what()).find(message) != std::string_view::npos) return;
        throw;
    } catch (const std::invalid_argument&) {
        if (message.empty()) return;
        throw;
    }
    throw std::runtime_error("accepted invalid module");
}

Object object(std::string source, std::initializer_list<std::string> symbols) {
    return compileObject({"module.cpp", std::move(source)}, symbols);
}

void interfaces() {
    auto globals = object("int seed=7; static int hidden; constexpr int width=4;", {"seed", "width"});
    CHECK(globals.module.functions.empty());
    CHECK(globals.symbols.size() == 2);
    CHECK(globals.module.globals.at(globals.symbols[1].index - 1) == 4);
    CHECK(globals.initializer == ir::none);
    auto consumer = object(R"(
        extern int input;
        extern int scale(int);
        int helper(int x) { return x+input; }
        int run(int x) { return scale(helper(x)); }
    )",
                           {"run"});
    CHECK(consumer.symbols.size() == 3);
    CHECK(consumer.symbols.front().imported);
    CHECK(consumer.symbols[0].name == "scale");
    CHECK(consumer.symbols[1].name == "input");
    CHECK(consumer.symbols.back().name == "run");
    ir::verify(consumer.module);
    auto local = object("extern int f(int); int f(int x){return x;}", {"f"});
    CHECK(local.symbols.size() == 1 && !local.symbols.front().imported);
    rejects([] { object("int x;", {"x", "x"}); }, "duplicate export");
    rejects([] { object("int x;", {"missing"}); }, "unknown export");
    rejects([] { object("extern int x=2;", {}); }, "external data");
    rejects([] { object("extern int x;", {"x"}); }, "public data");
    rejects([] { object("static int x;", {"x"}); }, "public data");
    rejects([] { object("static int f(){return 1;}", {"f"}); }, "public function");
    rejects([] { object("int f(int){return 1;} int f(double){return 2;}", {"f"}); }, "unique");
    rejects([] { object("int f(int); int g(){return f(1);}", {"g"}); }, "no definition");
    rejects([] { object("struct A{A(){}}; A x;", {"x"}); }, "data record");
    rejects([] { object("struct A{virtual int f(){return 0;}}; A x;", {"x"}); }, "data record");
    rejects([] { compile({"closed.cpp", "extern int x;int main(){return x;}"}); }, "external storage");

    // IR word types alone are insufficient to describe these interfaces.
    auto mismatch = [](std::string producer, std::string consumer) {
        auto a = object(producer, {"f"});
        auto b = object(consumer + " int run(){return 0;}", {"run"});
        std::array plan{LinkInstance{"a", &a}, LinkInstance{"b", &b, {{"g", {"a", "f"}}}}};
        rejects([&] { link(plan, {"b", "run"}); });
    };
    mismatch("int f(int n){return n;}", "extern bool g(int);");
    mismatch("int f(int* p){return *p;}", "extern int g(const int*);");
    mismatch("int f(int& p){return p;}", "extern int g(int*);");
    mismatch("struct Bid{int score,slot;}; Bid f;", "struct Bid{int slot,score;}; extern Bid g;");
    mismatch("int f[2][3];", "extern int g[3][2];");
}

const std::string contract = "struct Bid { int slot; int score; };\n";
const std::string worker = contract + R"(
    extern int serial;
    extern int total;
    struct Weight { virtual int apply(int x) const { return x; } };
    struct Triple : Weight { int apply(int x) const override { return 3*x; } };
    int allocate() { return ++serial; }
    int slot = allocate();
    static int privateScore;
    void init() { privateScore = slot * 2; }
    int count() { static int calls=0; return ++calls; }
    int (*next)() = count;
    Bid offer(int x) {
        Triple triple;
        const Weight& weight = triple;
        privateScore += weight.apply(x) + next();
        ++total;
        return Bid{slot, privateScore};
    }
)";
const std::string team = contract + R"(
    extern Bid left(int);
    extern Bid right(int);
    extern int tally;
    extern int players;
    int ready;
    void init() { ready = players; }
    int decide(int x) {
        Bid a = left(x);
        Bid b = right(7-x);
        Bid pick = a.score >= b.score ? a : b;
        return ready * 1000000 + pick.slot * 100000 + pick.score * 10 + tally;
    }
)";
const std::string complete = contract + R"(
    int calls, total, score1=6, score2=8;
    int decide(int x) {
        ++calls;
        score1 += 3*x + calls;
        score2 += 3*(7-x) + calls;
        total += 2;
        Bid pick = score1 >= score2 ? Bid{3, score1} : Bid{4, score2};
        return 4000000 + pick.slot*100000 + pick.score*10 + total;
    }
)";

std::string bytes(const Image& image) {
    std::ostringstream out(std::ios::binary);
    writeImage(out, image);
    return out.str();
}

void teamStrategy() {
    const auto arbiter = object(team, {"decide"});
    const auto hero = object(worker, {"offer"});
    const auto shared = object("int serial; int total; void init(){serial=2;}", {"serial", "total"});
    CHECK(!hero.functionCells.empty());
    const std::map<std::string, LinkTarget> imports{{"serial", {"shared", "serial"}},
                                                    {"total", {"shared", "total"}}};
    // Physical order is deliberately the reverse of the initializer dependencies.
    const std::array plan{LinkInstance{"team",
                                       &arbiter,
                                       {{"left", {"one", "offer"}},
                                        {"right", {"two", "offer"}},
                                        {"players", {"shared", "serial"}},
                                        {"tally", {"shared", "total"}}}},
                          LinkInstance{"one", &hero, imports}, LinkInstance{"two", &hero, imports},
                          LinkInstance{"shared", &shared}};
    for (auto level : {0u, 1u, 2u}) {
        CompileOptions options;
        options.optimization = level;
        auto source = compile({"complete.cpp", complete}, options);
        auto make = [&] { return buildImage(link(plan, {"team", "decide"}, level), level != 0); };
        auto linked = make();
        auto encoded = bytes(linked);
        CHECK(bytes(make()) == encoded); // linking never mutates a reusable input
        std::istringstream input(encoded, std::ios::binary);
        Instance restored(readImage(input)), modular(std::move(linked)),
            direct(buildImage(source, level != 0));
        for (auto instance : {&restored, &modular, &direct}) {
            CHECK(instance->initialize());
            CHECK(instance->initialize());
        }
        ir::Word a = 6, b = 8;
        for (ir::Word i = 1; i <= 128; ++i) {
            ir::Word x = (i * 13 + (i >> 2)) % 8;
            a += x * 3 + i;
            b += (7 - x) * 3 + i;
            auto expected = 4000000 + (a >= b ? 300000 + a * 10 : 400000 + b * 10) + 2 * i;
            for (auto instance : {&restored, &modular, &direct}) {
                CHECK(instance->run(std::array{x}));
                CHECK(instance->result() == expected);
            }
        }
    }
}

void importedCallbacks() {
    auto config = object("int offset=5; int scale(int n){return offset*n;}", {"scale", "offset"});
    auto rules = object(R"(
        extern int transform(int);
        extern int amount;
        int (*callback)(int) = transform;
        int* p = &amount;
        int decide(int n) { ++*p; return callback(n); }
    )",
                        {"decide"});
    std::array plan{LinkInstance{"config", &config},
                    LinkInstance{"rules",
                                 &rules,
                                 {{"transform", {"config", "scale"}}, {"amount", {"config", "offset"}}}}};
    for (auto level : {0u, 1u, 2u}) {
        Instance state(buildImage(link(plan, {"rules", "decide"}, level), level != 0));
        CHECK(state.initialize());
        for (ir::Word n = 1; n < 10; ++n) {
            CHECK(state.run(std::array{n}));
            CHECK(state.result() == n * (n + 5));
        }
    }
}
} // namespace

int main() {
    interfaces();
    teamStrategy();
    importedCallbacks();
    std::cout << "advcc object and team checks passed\n";
}
