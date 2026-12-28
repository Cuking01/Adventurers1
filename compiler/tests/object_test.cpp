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
    } catch (const std::invalid_argument& error) {
        if (std::string_view(error.what()).find(message) != std::string_view::npos) return;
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
    rejects([] { object("struct A{A(){} A(const A&){}}; A x;", {"x"}); }, "implicit copy/move");
    rejects([] { object("struct A{A(){} A(A&&,int=0){}}; A x;", {"x"}); }, "implicit copy/move");
    rejects([] { object("struct A{A(){} A(const A&)=delete;}; A x;", {"x"}); }, "implicit copy/move");
    rejects([] { object("struct A{~A(){}}; void take(A){}", {"take"}); }, "data record");
    rejects([] { object("struct A{virtual int f(){return 0;}}; A x;", {"x"}); }, "data record");
    rejects([] { compile({"closed.cpp", "extern int x;int main(){return x;}"}); }, "external storage");

    rejects([] { object("struct A{A(){} A(A&){}}; struct B:A{}; B x;", {"x"}); }, "data record");
    rejects([] { object("struct A{A(A&&){}}; struct B{A a;}; void f(B){}", {"f"}); }, "data record");
    rejects([] { object("enum {Wait,Cast}; decltype(Wait) f;", {"f"}); }, "named, non-local enumeration");
    // IR word types alone are insufficient to describe these interfaces.
    auto mismatch = [](std::string producer, std::string consumer) {
        auto a = object(producer, {"f"});
        auto b = object(consumer + " int run(){return 0;}", {"run"});
        std::array plan{LinkInstance{"a", &a}, LinkInstance{"b", &b, {{"g", {"a", "f"}}}}};
        rejects([&] { link(plan, {"b", "run"}); }, "incompatible import 'g' from 'a.f'");
    };
    mismatch("struct Bid{int n; Bid(int k):n(k){}}; Bid f{1};", "struct Bid{int n;}; extern Bid g;");
    mismatch("struct View{int* p; View(int* v):p(v){}}; void f(View){}",
             "struct View{const int* p; View(const int* v):p(v){}}; extern void g(View);");
    mismatch("int f(int n){return n;}", "extern bool g(int);");
    mismatch("int f(int* p){return *p;}", "extern int g(const int*);");
    mismatch("int f(int& p){return p;}", "extern int g(int*);");
    mismatch("union Bid{int score;}; Bid f;", "struct Bid{int score;}; extern Bid g;");
    mismatch("union Bid{int score,slot;}; Bid f;", "union Bid{int slot,score;}; extern Bid g;");
    mismatch("struct Bid{int score,slot;}; Bid f;", "struct Bid{int slot,score;}; extern Bid g;");
    mismatch("struct Bid{int score;}; Bid f;", "struct Bid{private: int score;}; extern Bid g;");
    mismatch("enum class Act{wait,cast}; Act f;", "enum class Act{wait,cast=2}; extern Act g;");
    mismatch("enum class Act{wait,cast}; Act f;", "enum class Act{wait,hit}; extern Act g;");
    mismatch("enum Act{wait,cast}; Act f;", "enum Act:int{wait,cast}; extern Act g;");
    mismatch("enum class Act{wait,cast}; struct Bid{Act a;}; Bid f;",
             "enum class Act{cast,wait}; struct Bid{Act a;}; extern Bid g;");
    mismatch("enum class Act{wait,cast}; Act f(int){return Act::cast;}",
             "enum class Act{wait,cast,hit}; extern Act g(int);");
    mismatch("int f[2][3];", "extern int g[3][2];");
    // Neither the template argument nor its instance ordering is a VM
    // value. Preserve the qualified template identity in the module key.
    const std::string header = R"(
        template<class> struct A;
        template<class> struct B;
        template<template<class> class C> struct State { int score; };
    )";
    mismatch(header + "State<A> f;", header + "extern State<B> g;");
    auto a = object(header + "State<B> before; State<A> score;", {"score"});
    auto b = object(header + "State<A> score;", {"score"});
    CHECK(a.symbols.front().type == b.symbols.front().type);
    mismatch("struct Bid{int score,slot;}; int Bid::*f;", "struct Bid{int slot,score;}; extern int Bid::*g;");
    mismatch("struct Bid{int score;}; int Bid::*f;", "struct Bid{int score;}; extern const int Bid::*g;");
    std::string bases = "struct A{int a;};struct B{int b;};";
    mismatch(bases + "struct P:A,B{}; P f;", bases + "struct P:B,A{}; extern P g;");
    mismatch(bases + "struct P:A{}; P f;", bases + "struct P:private A{}; extern P g;");
    mismatch(bases + "struct P:A,B{}; int(P::*f)()const;",
             bases + "struct P:B,A{}; extern int(P::*g)()const;");
}

void sharedEnums() {
    auto policy = object(R"(
        enum class Act {none = -1, hit, cast = 1 + 2, ult = cast};
        struct Bid {Act first, second;};
        Bid propose() {return {Act::none, Act::cast};}
    )",
                         {"propose"});
    auto team = object(R"(
        enum class Act : int {none = -1, hit = 0, cast = 3, ult = 3};
        struct Bid {Act first, second;};
        extern Bid offer();
        int decide() {
            Bid b = offer();
            return b.first == Act::none && b.second == Act::ult ? 11 : 0;
        }
    )",
                       {"decide"});
    std::array plan{LinkInstance{"team", &team, {{"offer", {"hero", "propose"}}}},
                    LinkInstance{"hero", &policy}};
    for (unsigned level : {0u, 1u, 2u}) {
        Instance state(buildImage(link(plan, {"team", "decide"}, level), level != 0));
        CHECK(state.initialize() && state.run({}) && state.result() == 11);
    }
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

void aliasComparisons() {
    const std::string header = R"(
        extern int a(int); extern int b(int);
        extern int x[2]; extern int y[2];
        constexpr auto fn=&a;
        constexpr auto data=&x[1];
    )";
    // Distinct import names do not imply distinct identities, even in
    // an expression that looks only at frozen pointer values.
    for (auto expression : {"constexpr bool same=&a==&b;", "constinit bool same=&x[0]!=&y[0];",
                            "constexpr auto other=&y[1]; static_assert(data!=other);",
                            "int test(){if constexpr(fn!=&b)return 1;return 0;}"})
        rejects([&] { object(header + expression, {}); }, "comparison depends on module bindings");
    // Binding to an export of the importing instance is possible too.
    rejects([&] { object(header + "int f(int n){return n;} static_assert(fn!=&f);", {"f"}); },
            "comparison depends on module bindings");
    rejects([&] { object(header + "int v[2]; static_assert(data!=&v[1]);", {"v"}); },
            "comparison depends on module bindings");
    object(R"(
        extern int f(int); extern int n;
        int f(int i){return i;} int g(int i){return i;} int n, m;
        static_assert(&f!=&g && &n!=&m);
    )",
           {});
    compile({"single.cpp", R"(
        extern int f(int); extern int g(int); extern int n; extern int m;
        constexpr bool different=&f!=&g && &n!=&m;
        int f(int i){return i;} int g(int i){return i;} int n, m;
        int main(){return different;}
    )"});
    const auto provider = object("int rate(int n){return n;} int cells[2]={5,6};", {"rate", "cells"});
    const auto reader = object(header + R"(
        static int local(int n){return n;} static int v[2];
        static_assert(fn==&a && fn!=nullptr && data==&x[1] && data!=&x[0]);
        static_assert(fn!=&local && data!=&v[1] && (true || fn==&b));
        bool sameFunction=fn==&b;
        const bool sameData=data==&y[1];
        int run(){return sameFunction*1000+(&a==&b)*100+sameData*10+(&x[1]==&y[1]);}
    )",
                               {"run"});
    // Reuse the object with all four combinations of shared and
    // independent providers. Global initializers and run() must agree.
    for (auto f : {false, true})
        for (auto d : {false, true}) {
            const std::array plan{LinkInstance{"left", &provider}, LinkInstance{"right", &provider},
                                  LinkInstance{"team",
                                               &reader,
                                               {{"a", {"left", "rate"}},
                                                {"b", {f ? "left" : "right", "rate"}},
                                                {"x", {"left", "cells"}},
                                                {"y", {d ? "left" : "right", "cells"}}}}};
            for (auto level : {0u, 1u, 2u}) {
                auto program = advcc::link(plan, {"team", "run"}, level);
                std::istringstream in(bytes(buildImage(program, level != 0)), std::ios::binary);
                Instance vm(readImage(in));
                CHECK(vm.initialize() && vm.run({}));
                CHECK(vm.result() == (f ? 1100u : 0u) + (d ? 11u : 0u));
            }
        }
}

// A single record holds a raw integer that resembles a member pointer,
// two imported data addresses and two different kinds of code address.
// Only the relevant parts of each cell may change during link and pruning.
void mixedRelocations() {
    const auto data = object(R"(
        using U=unsigned long long;
        U unused(U x) { return x-12; }
        U pool[3]={2,5,8};
        U convert(U x) { return x*13+pool[1]; }
    )",
                             {"pool", "convert"});
    const auto arbiter = object(R"(
        using U=unsigned long long;
        extern U left(U);
        extern U right(U);
        U decide(U x) {
            U a=left(x), b=right(a), c=left(b);
            return a*3+b*7+c*11;
        }
    )",
                                {"decide"});
    const std::string declarations = R"(
        using U=unsigned long long;
        extern U pool[3];
        extern U convert(U);
        struct Pad { U v=2; };
        struct Stats { U hp=4; U read(U x) const { return x+hp; } };
        struct Hero : Pad, Stats {};
        using Method=U(Hero::*)(U) const;
        using Callback=U(*)(U);
        struct Table { U mark; U* p; U* end; Method action; Callback rate; };
    )";
    for (auto qualifier : {"constexpr ", "constinit ", "const ", ""}) {
        auto source = declarations + qualifier + R"(
            Table table{0x100000002ULL,pool+1,pool+3,&Stats::read,convert};
            U step(U x) {
                Hero h;
                h.hp=x+*table.p;
                U value=(h.*table.action)(table.mark);
                if (x&1) *table.p+=2;
                return table.rate(value)+(table.end-table.p);
            }
        )";
        const auto hero = object(source, {"step"});
        auto binding = [&](const char* name, const char* provider) {
            return LinkInstance{
                name, &hero, {{"pool", {provider, "pool"}}, {"convert", {provider, "convert"}}}};
        };
        for (bool shared : {false, true}) {
            const std::array plan{
                binding("first", "a"), LinkInstance{"a", &data},
                LinkInstance{"team", &arbiter, {{"left", {"first", "step"}}, {"right", {"second", "step"}}}},
                binding("second", shared ? "a" : "b"), LinkInstance{"b", &data}};
            for (auto level : {0u, 1u, 2u}) {
                auto program = advcc::link(plan, {"team", "decide"}, level);
                std::istringstream in(bytes(buildImage(program, level != 0)), std::ios::binary);
                Instance vm(readImage(in));
                CHECK(vm.initialize());
                ir::Word first = 5, second = 5;
                auto expected = [](ir::Word& cell, ir::Word x) {
                    auto value = x + cell + 0x100000002ULL;
                    if (x & 1) cell += 2;
                    return value * 13 + cell + 2;
                };
                for (ir::Word i = 0; i < 128; ++i) {
                    auto x = i * 10237;
                    auto a = expected(first, x);
                    auto b = expected(shared ? first : second, a);
                    auto c = expected(first, b);
                    CHECK(vm.run(std::array{x}));
                    CHECK(vm.result() == a * 3 + b * 7 + c * 11);
                }
            }
        }
    }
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

void headerDeclarations() {
    auto definitions = object(R"(
        extern int n;
        extern int n;
        extern int table[];
        extern int table[3];
        int n=42;
        int table[]={1,2,3};
        extern int table[];
        extern const int capacity;
        constexpr int capacity=3;
    )",
                              {"n", "table", "capacity"});
    CHECK(definitions.module.globals.size() == 5);
    CHECK(definitions.symbols.size() == 3 && definitions.symbols[1].cells == 3);
    for (const auto& symbol : definitions.symbols)
        CHECK(!symbol.imported);
    auto declaration = object("extern int table[]; extern int table[3]; extern int table[];", {});
    CHECK(declaration.symbols.size() == 1 && declaration.symbols[0].imported);
    CHECK(declaration.module.globals.size() == 3);
    rejects([] { object("extern int x; int x; int x;", {}); }, "redefinition");
    rejects([] { object("extern int x; double x=0;", {}); }, "conflicting declaration");
    rejects([] { object("extern int x; static int x;", {}); }, "conflicting declaration");
    rejects([] { object("extern int x[2]; int x[3];", {}); }, "conflicting declaration");
    rejects([] { object("extern int x[];", {}); }, "array bound");
}

void staticBindings() {
    // Both sides depend on the other. All address constants must be in
    // the image before any decisions, so there is no dynamic cycle.
    auto library = object(R"(
        extern int head(int);
        int values[3]={1,2,3};
        int inc(int x){return head(x)+1;}
    )",
                          {"values", "inc"});
    auto caller = object(R"(
        extern int values[3];
        extern int inc(int);
        int unused(int n){return n-1;}
        int head(int n){return n+3;}
        using Action = int(*)(int);
        struct Rule { Action op; int* value; int margin; };
        Rule rule{&inc, &values[1], 2};
        Action callbacks[3]={inc, head, nullptr};
        int (&alias)(int)=head;
        int& counter=values[2];
        int decide(){
            if(callbacks[0]!=rule.op || callbacks[1]!=alias || callbacks[2]) return 0;
            ++counter;
            return rule.op(*rule.value) + callbacks[1](rule.margin) + counter;
        }
    )",
                         {"decide", "head"});
    CHECK(caller.initializer == ir::none && library.initializer == ir::none);
    CHECK(caller.functionCells.size() == 4 && caller.globalCells.size() == 2);
    const std::array plan{
        LinkInstance{"team", &caller, {{"values", {"library", "values"}}, {"inc", {"library", "inc"}}}},
        LinkInstance{"library", &library, {{"head", {"team", "head"}}}}};
    for (auto level : {0u, 1u, 2u}) {
        auto linked = advcc::link(plan, {"team", "decide"}, level);
        CHECK(linked.initializer == ir::none);
        CHECK(linked.functionCells.size() == 4);
        if (level == 0) {
            auto again = linked;
            ir::optimize(again.module, 2);
            pruneFunctions(again);
            Instance optimized(buildImage(again));
            CHECK(optimized.initialize() && optimized.run() && optimized.result() == 15);
        }
        auto image = buildImage(linked, level != 0);
        std::istringstream input(bytes(image), std::ios::binary);
        Instance a(std::move(image)), b(readImage(input));
        for (auto* instance : {&a, &b}) {
            CHECK(instance->initialize());
            for (ir::Word i = 0; i < 12; ++i) {
                CHECK(instance->run({}));
                CHECK(instance->result() == 15 + i);
            }
        }
    }
    // An actual function call must still make the cycle invalid.
    auto dynamic = object(R"(
        extern int head(int);
        int initial(){return head(0);}
        int values[3]={initial(),2,3};
        int inc(int x){return head(x)+1;}
    )",
                          {"values", "inc"});
    auto cyclic = plan;
    cyclic[1].object = &dynamic;
    rejects([&] { advcc::link(cyclic, {"team", "decide"}); });
}

void constantPointers() {
    std::string api = R"(
        struct View { const int* first; const int* last; const char* name; int (*bonus)(int); };
    )";
    auto policy = object(api + R"(
        constexpr int table[] = {1,3,4,7};
        constexpr int plusOne(int n) { return n+1; }
        constexpr View view{table+1,table+4,"active",plusOne};
    )",
                         {"view"});
    CHECK(policy.initializer == ir::none);
    CHECK(policy.globalCells.size() == 2);
    CHECK(policy.pastEndCells.size() == 1);
    CHECK(policy.functionCells.size() == 1);
    auto team = object(api + R"(
        extern const View left;
        extern const View right;
        int total(const View& v) {
            return *v.first+v.last[-1]+v.name[0]+v.bonus(int(v.last-v.first));
        }
        int decide() {
            if (left.first==right.first || left.name==right.name || left.bonus==right.bonus) return -1;
            return total(left)+total(right);
        }
    )",
                       {"decide"});
    const std::array plan{LinkInstance{"team", &team, {{"left", {"a", "view"}}, {"right", {"b", "view"}}}},
                          LinkInstance{"a", &policy}, LinkInstance{"b", &policy}};
    for (auto level : {0u, 1u, 2u}) {
        Instance vm(buildImage(advcc::link(plan, {"team", "decide"}, level), level != 0));
        CHECK(vm.initialize() && vm.run({}) && vm.result() == 222);
    }
}

void staticLists() {
    const std::string header = R"(
        namespace std {
        template<class T> struct initializer_list {
            const T* first;
            unsigned count;
            constexpr const T* begin() const {return first;}
            constexpr const T* end() const {return first + count;}
        };
        }
        using Row=std::initializer_list<int>;
    )";
    auto policy = object(header + R"(
        using Action=int(*)(int);
        int next(int n){return n+1;}
        constexpr Row source={2,5};
        constexpr auto alias=source;
        constexpr auto stop=source.end();
        constinit std::initializer_list<Action> ops={next};
        const int* data(){return source.begin();}
        int score(){
            static constinit Row bonus={3};
            if(alias.begin()!=data() || alias.end()!=stop) return -10;
            return ops.begin()[0](alias.begin()[1])+*bonus.begin();
        }
    )",
                         {"data", "score"});
    CHECK(policy.initializer == ir::none);
    CHECK(policy.globalCells.size() == 4 && policy.pastEndCells.size() == 1);
    CHECK(policy.functionCells.size() == 1);
    auto team = object(R"(
        extern const int* left();
        extern const int* right();
        extern int a();
        extern int b();
        int decide(){return left()==right() ? -1 : a()+b();}
    )",
                       {"decide"});
    const std::array plan{LinkInstance{"team",
                                       &team,
                                       {{"left", {"one", "data"}},
                                        {"right", {"two", "data"}},
                                        {"a", {"one", "score"}},
                                        {"b", {"two", "score"}}}},
                          LinkInstance{"one", &policy}, LinkInstance{"two", &policy}};
    for (auto level : {0u, 1u, 2u}) {
        Instance vm(buildImage(advcc::link(plan, {"team", "decide"}, level), level != 0));
        CHECK(vm.initialize() && vm.run({}) && vm.result() == 18);
    }
    const auto aggregate = header + "struct Plan { int tag; Row row; };";
    auto book = object(aggregate + R"(
        struct Defaults { Row costs = {3,4}; };
        constexpr auto plan=Plan{8,{1,5}};
        constexpr Plan backup=plan;
        constexpr Defaults defaults{};
        static_assert(plan.row.begin()[1]==5 && defaults.costs.begin()[0]==3);
        const int* data(){return backup.row.begin();}
        int score(){
            static constexpr Plan extra{3,{6,7}};
            static constexpr auto end=extra.row.end();
            if(data()!=plan.row.begin() || end!=extra.row.end()) return -10;
            return data()[1]+end[-1]+defaults.costs.begin()[1];
        }
    )",
                       {"data", "score"});
    CHECK(book.initializer == ir::none);
    auto books = plan;
    books[1].object = books[2].object = &book;
    for (auto level : {0u, 1u, 2u}) {
        Instance vm(buildImage(advcc::link(books, {"team", "decide"}, level), level != 0));
        CHECK(vm.initialize() && vm.run({}) && vm.result() == 32);
    }
    for (auto spec : {"constexpr", "constinit"}) {
        for (auto init : {" Plan p(1,Row{2,3});", " Plan p{1,pass({2,3})};", " Plan p=make();"})
            rejects(
                [&] {
                    object(
                        aggregate +
                            "constexpr Row pass(Row r){return r;} constexpr Plan make(){return {1,{2,3}};}" +
                            spec + init,
                        {});
                },
                "non-null pointer cannot escape");
    }
    auto unused = object(header + "constexpr Row row={2,3};static_assert(row.begin()[1]==3);", {});
    CHECK(unused.module.globals.empty() && unused.initializer == ir::none);
    // Copying a temporary list view must not promote its backing storage.
    for (auto spec : {"constexpr", "constinit"})
        rejects(
            [&] { object(header + "constexpr Row bad(){return {2,3};}" + spec + " Row view=bad();", {}); },
            "non-null pointer cannot escape");
    rejects(
        [&] { object(header + "constexpr Row pass(Row a){return a;} constinit Row copy=pass({3});", {}); },
        "non-null pointer cannot escape");
    rejects([&] { object(header + "constexpr auto p=Row{1,2}.begin();", {}); },
            "non-null pointer cannot escape");
    rejects([&] { object(header + "int f(){constexpr Row view={1,2};return *view.begin();}", {"f"}); },
            "non-null pointer cannot escape");
}

void mutablePointers() {
    auto bank = object("int cells[3]={11,20,31};", {"cells"});
    auto client = object(R"(
        extern int cells[3];
        struct View { int* middle; int* end; };
        constexpr View span{cells + 1, cells + 3};
        static_assert(span.end - span.middle == 2);
        int decide() { return ++*span.middle + span.end[-1]; }
    )",
                         {"decide"});
    CHECK(client.initializer == ir::none);
    CHECK(client.globalCells.size() == 1 && client.pastEndCells.size() == 1);
    const std::array plan{LinkInstance{"client", &client, {{"cells", {"bank", "cells"}}}},
                          LinkInstance{"bank", &bank}};
    for (auto level : {0u, 1u, 2u}) {
        Instance vm(buildImage(advcc::link(plan, {"client", "decide"}, level), level != 0));
        CHECK(vm.initialize() && vm.run({}) && vm.result() == 52);
        CHECK(vm.run({}) && vm.result() == 53);
    }
}

void constantInitialization() {
    auto bank = object("constinit int table[2]={2,3}; int twice(int x){return 2*x;}", {"table", "twice"});
    auto client = object(R"(
        extern constinit int table[2];
        extern int twice(int);
        struct Plan { int* first; int* end; int (*call)(int); };
        constinit Plan plan{table,table+2,twice};
        constinit int& counter=table[1];
        int decide() {
            static constinit int calls = 4;
            static constinit int* cursor = table + 1;
            if (&counter!=cursor || cursor+1!=plan.end) return -1;
            ++calls;
            return plan.call(++counter + *plan.first) + calls;
        }
    )",
                         {"decide"});
    CHECK(client.initializer == ir::none && bank.initializer == ir::none);
    CHECK(client.globalCells.size() == 3 && client.pastEndCells.size() == 1);
    CHECK(client.functionCells.size() == 1);
    CHECK(client.module.globals.size() == 8); // two import cells, four named cells, two statics, no guards
    const std::array plan{
        LinkInstance{"client", &client, {{"table", {"bank", "table"}}, {"twice", {"bank", "twice"}}}},
        LinkInstance{"bank", &bank}};
    for (auto level : {0u, 1u, 2u}) {
        Instance vm(buildImage(advcc::link(plan, {"client", "decide"}, level), level != 0));
        CHECK(vm.initialize() && vm.run({}) && vm.result() == 17);
        CHECK(vm.run({}) && vm.result() == 20);
    }
}

void covariantResults() {
    auto policy = object(R"(
        struct Quota { int n=4; };
        struct Target { int hp=10; virtual Target* choose(bool ok)=0; };
        struct Unit : Quota, Target {
            Unit* choose(bool ok) override { return ok ? this : nullptr; }
        };
        struct Boss : Unit {};
        Boss boss;
        int score(int cost) {
            Target* receiver=&boss;
            Target* (Target::*select)(bool)=&Target::choose;
            if ((receiver->*select)(false)) return -1;
            Target* target=(receiver->*select)(true);
            if (target!=receiver) return -2;
            target->hp-=cost;
            return boss.hp + boss.n;
        }
    )",
                         {"score"});
    // Unit and Boss need the same result projection and share one adapter.
    int adapters = 0;
    for (const auto& fn : policy.module.functions)
        if (fn.name.starts_with("$covariant.")) ++adapters;
    CHECK(adapters == 1);
    auto team = object("extern int left(int);extern int right(int);"
                       "int decide(){return left(1)*100+right(3);}",
                       {"decide"});
    const std::array plan{LinkInstance{"team", &team, {{"left", {"a", "score"}}, {"right", {"b", "score"}}}},
                          LinkInstance{"a", &policy}, LinkInstance{"b", &policy}};
    for (auto level : {0u, 1u, 2u}) {
        Instance vm(buildImage(advcc::link(plan, {"team", "decide"}, level), level != 0));
        CHECK(vm.initialize() && vm.run({}) && vm.result() == 1311);
        CHECK(vm.run({}) && vm.result() == 1208);
    }
}

void memberPointers() {
    auto provider = object(contract + R"(
        int Bid::*key = &Bid::score;
        int Bid::*select(bool score) { return score ? key : &Bid::slot; }
    )",
                           {"key", "select"});
    auto caller = object(contract + R"(
        extern int Bid::*key;
        extern int Bid::*select(bool);
        int decide() {
            Bid bid{9, 42};
            bid.*key += bid.*select(false);
            return bid.*select(true);
        }
    )",
                         {"decide"});
    CHECK(provider.globalCells.empty() && provider.functionCells.empty());
    const std::array modules{
        LinkInstance{"team", &caller, {{"key", {"member", "key"}}, {"select", {"member", "select"}}}},
        LinkInstance{"member", &provider}};
    for (auto level : {0u, 1u, 2u}) {
        Instance machine(buildImage(advcc::link(modules, {"team", "decide"}, level), level != 0));
        CHECK(machine.initialize() && machine.run({}));
        CHECK(machine.result() == 51);
    }
}

void methodPointers() {
    std::string api =
        "struct Data { int x; int read(int n)const{return x+n;} }; using Op=int(Data::*)(int)const; ";
    auto source = object(api + R"(
        int state;
        Op method=&Data::read;
        Op next(){++state;return method;}
    )",
                         {"method", "next"});
    CHECK(source.functionCells.size() == 1);
    CHECK(source.initializer == ir::none);
    auto team = object(api + R"(
        extern Op method;
        extern Op next();
        int decide() {
            Data node{41};
            return (node.*method)(1)+(node.*next())(3);
        }
    )",
                       {"decide"});
    auto other = object("struct Data{int x; int read(int n){return n;}};int(Data::*method)(int)=&Data::read;",
                        {"method"});
    std::array plan{LinkInstance{"team", &team, {{"method", {"a", "method"}}, {"next", {"b", "next"}}}},
                    LinkInstance{"a", &source}, LinkInstance{"b", &source}};
    for (auto level : {0u, 1u, 2u}) {
        Instance vm(buildImage(advcc::link(plan, {"team", "decide"}, level), level != 0));
        CHECK(vm.initialize() && vm.run({}) && vm.result() == 86);
        CHECK(vm.run({}) && vm.result() == 86);
    }
    plan[1].object = &other;
    rejects([&] { advcc::link(plan, {"team", "decide"}); });
}

void staticReferences() {
    auto policy = object(R"(
        int total=1;
        constexpr int& alias=total;
        using Fn=int(int);
        constexpr int accumulate(int n){return n+2;}
        constexpr Fn& fn=accumulate;
        constexpr const int& boost=4;
        int run(int adjustment){return alias+=fn(adjustment)+boost;}
    )",
                         {"run"});
    CHECK(policy.initializer == ir::none && policy.functionCells.size() == 1 &&
          policy.globalCells.size() == 2);
    auto team =
        object("extern int a(int); extern int b(int); int decide(){return a(1)*100+b(2);}", {"decide"});
    std::array plan{LinkInstance{"team", &team, {{"a", {"first", "run"}}, {"b", {"second", "run"}}}},
                    LinkInstance{"first", &policy}, LinkInstance{"second", &policy}};
    for (auto level : {0u, 1u, 2u}) {
        auto linked = advcc::link(plan, {"team", "decide"}, level);
        CHECK(linked.initializer == ir::none && linked.functionCells.size() == 2);
        Instance vm(buildImage(linked, level != 0));
        CHECK(vm.initialize() && vm.run({}) && vm.result() == 809);
        CHECK(vm.run({}) && vm.result() == 1517);
    }
    auto unused =
        object("constexpr int x=1;constexpr auto& a=x;constexpr const int& b=4;static_assert(a+b==5);", {});
    CHECK(unused.module.globals.empty() && unused.initializer == ir::none);
}

void referenceMembers() {
    auto policy = object(R"(
        int state[] = {1, 2};
        struct View { int& value; const int& scale; };
        constexpr View views[] = {{state[0], 2}, {state[1], 3}};
        constexpr auto observe(int& n) { return [&n]{return n;}; }
        constexpr auto stock = observe(state[1]);
        int run(int slot) {
            views[slot].value += views[slot].scale;
            return views[0].value * 10 + stock();
        }
    )",
                         {"run"});
    CHECK(policy.initializer == ir::none && policy.globalCells.size() == 5);
    auto team =
        object("extern int a(int); extern int b(int); int decide(){return a(0)*100+b(1);}", {"decide"});
    std::array plan{LinkInstance{"team", &team, {{"a", {"first", "run"}}, {"b", {"second", "run"}}}},
                    LinkInstance{"first", &policy}, LinkInstance{"second", &policy}};
    for (auto level : {0u, 1u, 2u}) {
        auto linked = advcc::link(plan, {"team", "decide"}, level);
        CHECK(linked.initializer == ir::none);
        Instance vm(buildImage(linked, level != 0));
        CHECK(vm.initialize() && vm.run({}) && vm.result() == 3215);
        CHECK(vm.run({}) && vm.result() == 5218);
    }
}

void referenceCallbacks() {
    auto provider = object("int state; int apply(int x){state+=x;return state;}", {"apply"});
    auto rules = object(R"(
        using Rule = int(int);
        extern int add(int);
        struct Slot { int cost; Rule& run; };
        constexpr Slot slots[] = {{2, add}, {3, add}};
        constexpr auto bind(Rule& f) { return [f](int n){return f(n);}; }
        constexpr auto finish = bind(add);
        int step(int i){return finish(slots[i].run(slots[i].cost));}
    )",
                        {"step"});
    CHECK(rules.initializer == ir::none && rules.functionCells.size() == 3);
    auto team =
        object("extern int a(int); extern int b(int); int decide(){return 100*a(0)+b(1);}", {"decide"});
    std::array plan{LinkInstance{"team", &team, {{"a", {"first", "step"}}, {"b", {"second", "step"}}}},
                    LinkInstance{"first", &rules, {{"add", {"left", "apply"}}}},
                    LinkInstance{"second", &rules, {{"add", {"right", "apply"}}}},
                    LinkInstance{"left", &provider}, LinkInstance{"right", &provider}};
    for (auto level : {0u, 1u, 2u}) {
        auto linked = advcc::link(plan, {"team", "decide"}, level);
        CHECK(linked.initializer == ir::none && linked.functionCells.size() == 6);
        Instance vm(buildImage(linked, level != 0));
        CHECK(vm.initialize() && vm.run({}) && vm.result() == 406);
        CHECK(vm.run({}) && vm.result() == 1218);
    }
}

void exportedCallbacks() {
    auto rules = object(R"(
        template<class T> T boost(T n){return n*4;}
        using Rule=int(*)(int);
        constexpr Rule callback = boost;
    )",
                        {"callback"});
    auto caller = object(
        "using Rule=int(*)(int);extern const Rule callback; int decide(){return callback(8);}", {"decide"});
    CHECK(rules.initializer == ir::none && rules.functionCells.size() == 1);
    std::array plan{LinkInstance{"team", &caller, {{"callback", {"rules", "callback"}}}},
                    LinkInstance{"rules", &rules}};
    for (auto level : {0u, 1u, 2u}) {
        Instance vm(buildImage(advcc::link(plan, {"team", "decide"}, level), level != 0));
        CHECK(vm.initialize() && vm.run({}) && vm.result() == 32);
    }
}

void exportOrder() {
    // Manifest caching sorts the requested export set. An API caller can
    // request the same set in a different order, including constexpr data
    // with no other runtime use in the producer.
    const std::string source = R"(
        using Rule=int(*)(int);
        template<class T> T boost(T n) { return n*4; }
        constexpr Rule rate=boost;
        constexpr int weights[2]={5,7};
        constexpr int seed=42;
        constexpr const int* end=weights+2;
    )";
    const auto direct = object(source, {"seed", "weights", "rate", "end"});
    const auto sorted = object(source, {"end", "rate", "seed", "weights"});
    CHECK(direct.symbols[0].name == "seed" && sorted.symbols[0].name == "end");
    const auto caller = object(R"(
        using Rule=int(*)(int);
        extern const Rule rate;
        extern const int weights[2];
        extern const int seed;
        extern const int* const end;
        int run() {return seed+rate(weights[1])+int(end-weights);}
    )",
                               {"run"});
    for (unsigned level : {0u, 1u, 2u}) {
        auto image = [&](const Object& obj) {
            std::array plan{LinkInstance{"team", &caller}, LinkInstance{"data", &obj}};
            for (auto name : {"seed", "weights", "rate", "end"})
                plan[0].bindings.emplace(name, LinkTarget{"data", name});
            return buildImage(advcc::link(plan, {"team", "run"}, level), level != 0);
        };
        auto expected = image(sorted);
        CHECK(bytes(image(direct)) == bytes(expected));
        Instance vm(std::move(expected));
        CHECK(vm.initialize() && vm.run() && vm.result() == 72);
    }
}

void callbackArguments() {
    const std::string api = "template<auto F> struct Pick { int score; };";
    const auto rules = object(api + R"(
        int other(int x) {return x+1;}
        constexpr auto earlier=&other;
        int rate(int x) {return x*3;}
        Pick<&rate> item{7};
        Pick<&rate> make() {return {9};}
    )",
                              {"rate", "other", "item", "make"});
    const auto caller = object(api + R"(
        extern int apply(int);
        extern Pick<&apply> selected;
        extern Pick<&apply> offer();
        int run() {return apply(selected.score)+offer().score;}
    )",
                               {"run"});
    const auto relay = object(api + R"(
        extern int alias(int);
        Pick<&alias> next{11};
    )",
                              {"next"});
    // An IR producer may export one function under two different names.
    auto exported = rules;
    auto alias = exported.symbols.front();
    CHECK(alias.name == "rate");
    alias.name = "alternative";
    exported.symbols.push_back(alias);
    // Local names and the order in which constant evaluation discovers
    // callbacks differ. Only the final binding determines the argument.
    for (unsigned level : {0u, 1u, 2u}) {
        std::array plan{
            LinkInstance{"team",
                         &caller,
                         {{"apply", {"a", "rate"}}, {"selected", {"a", "item"}}, {"offer", {"a", "make"}}}},
            LinkInstance{"relay", &relay, {{"alias", {"a", "rate"}}}}, LinkInstance{"a", &exported},
            LinkInstance{"b", &exported}};
        auto build = [&] { return advcc::link(plan, {"team", "run"}, level); };
        auto check = [&](unsigned expected) {
            Instance vm(buildImage(build(), level != 0));
            CHECK(vm.initialize() && vm.run() && vm.result() == expected);
        };
        check(30);
        auto& names = plan[0].bindings;
        names["apply"] = {"a", "alternative"};
        check(30);
        names["apply"] = {"b", "alternative"};
        rejects(build, "function pointer template argument mismatch");
        names["apply"] = {"a", "other"};
        rejects(build, "function pointer template argument mismatch");
        names["apply"] = {"a", "rate"};
        names["offer"] = {"b", "make"};
        rejects(build, "function pointer template argument mismatch");
        names["offer"] = {"a", "make"};
        names["selected"] = {"relay", "next"};
        check(42);
        plan[1].bindings["alias"] = {"a", "alternative"};
        check(42);
        plan[1].bindings["alias"] = {"b", "rate"};
        rejects(build, "function pointer template argument mismatch");
    }

    // Internal functions, methods and specializations have no independently
    // bindable identity in the C++ object interface.
    for (auto source : {"static int hidden(int x){return x;} Pick<&hidden> value;",
                        "struct Hero {int hp; int read()const{return hp;}}; Pick<&Hero::read> value;",
                        "template<class T>T add(T n){return n+1;} Pick<&add<int>> value;"})
        rejects([&] { object(api + source, {"value"}); }, "public non-template free function");
    rejects([&] { object(api + "union Pair{int a,b;}; Pick<&Pair::a> value;", {"value"}); },
            "overlapping union members");
    const auto hidden =
        object(api + "int rate(int x){return x;} Pick<&rate> out; int run(){return 0;}", {"out", "run"});
    std::array missing{LinkInstance{"entry", &hidden}};
    rejects([&] { advcc::link(missing, {"entry", "run"}); }, "function import or export");
    const auto null =
        object("using F=int(*)(int); template<F fn>struct Rule { int n; }; Rule<nullptr> v;", {"v"});
    CHECK(null.symbols.front().typeFunctions.empty());
}

void viewInterfaces() {
    const std::string api = R"(
        struct Range {
            int* first;
            int length;
            constexpr Range(int* p, int n) : first(p), length(n) {}
        };
        struct Window : Range {
            using Range::Range;
            int& back() const {return first[length-1];}
        };
    )";
    auto worker = object(api + R"(
        int cells[] = {1, 2, 3};
        Window all(cells,3);
        Window tail(Window w) { return Window(w.first+1,w.length-1); }
    )",
                         {"all", "tail"});
    auto team = object(api + R"(
        extern Window left;
        extern Window right;
        extern Window select(Window);
        int decide() {
            auto a = select(left);
            auto b = select(right);
            a.back() += *a.first;
            b.back() += 1;
            return left.back()*100 + right.back();
        }
    )",
                       {"decide"});
    std::array plan{
        LinkInstance{
            "team",
            &team,
            {{"select", {"first", "tail"}}, {"left", {"first", "all"}}, {"right", {"second", "all"}}}},
        LinkInstance{"first", &worker}, LinkInstance{"second", &worker}};
    for (auto level : {0u, 1u, 2u}) {
        Instance vm(buildImage(advcc::link(plan, {"team", "decide"}, level), level != 0));
        CHECK(vm.initialize() && vm.run({}) && vm.result() == 504);
        CHECK(vm.run({}) && vm.result() == 705);
    }
}

void unionInterfaces() {
    const std::string api = "union Pick{int slot;int range[3];};";
    auto rules = object(api + R"(
        Pick select(int x) {
            Pick p{x};
            p.range[0] = x;
            p.range[1] = x + 1;
            p.range[2] = 10*x;
            return p;
        }
        Pick last{3};
    )",
                        {"select", "last"});
    auto team = object(api + R"(
        extern Pick select(int);
        extern Pick last;
        int decide() {
            Pick p=select(last.slot++);
            return p.range[0]+p.range[1]+p.range[2];
        }
    )",
                       {"decide"});
    std::array plan{
        LinkInstance{"team", &team, {{"select", {"rules", "select"}}, {"last", {"rules", "last"}}}},
        LinkInstance{"rules", &rules}};
    for (auto level : {0u, 1u, 2u}) {
        Instance vm(buildImage(advcc::link(plan, {"team", "decide"}, level), level != 0));
        CHECK(vm.initialize() && vm.run({}) && vm.result() == 37);
        CHECK(vm.run({}) && vm.result() == 49);
    }
}

void unionCallbacks() {
    auto provider = object("int n; int tick(int x){n+=x;return n;}", {"tick"});
    auto consumer = object(R"(
        extern int add(int);
        constexpr int twice(int n){return 2*n;}
        union Cell { int id; int (*call)(int); const int* data; };
        constexpr int bonus=7;
        constexpr Cell rows[]={{1},{.call=twice},{.call=add},{.data=&bonus},{99}};
        static_assert(rows[1].call(3)==6 && *rows[3].data==7);
        int run() {
            return rows[1].call(rows[0].id) + rows[2].call(*rows[3].data) + rows[4].id;
        }
    )",
                           {"run"});
    CHECK(consumer.initializer == ir::none && consumer.functionCells.size() == 2);
    CHECK(consumer.globalCells.size() == 1);
    auto team = object("extern int a();extern int b();int decide(){return a()*1000+b();}", {"decide"});
    std::array plan{LinkInstance{"team", &team, {{"a", {"first", "run"}}, {"b", {"second", "run"}}}},
                    LinkInstance{"first", &consumer, {{"add", {"left", "tick"}}}},
                    LinkInstance{"second", &consumer, {{"add", {"right", "tick"}}}},
                    LinkInstance{"left", &provider}, LinkInstance{"right", &provider}};
    for (auto level : {0u, 1u, 2u}) {
        auto linked = advcc::link(plan, {"team", "decide"}, level);
        CHECK(linked.initializer == ir::none && linked.functionCells.size() == 4);
        Instance vm(buildImage(linked, level != 0));
        CHECK(vm.initialize() && vm.run({}) && vm.result() == 108108);
        CHECK(vm.run({}) && vm.result() == 115115);
    }
}

void constantCallbacks() {
    auto provider = object("int state; int tick(int n){state+=n;return state;}", {"tick"});
    auto consumer = object(R"(
        extern int add(int);
        constexpr int twice(int n){return 2*n;}
        struct Row{int n; int(*fn)(int);};
        constexpr Row rows[]={{3,&add},{1,twice},{2,nullptr}};
        static_assert(rows[1].fn(6)==12);
        int run(){
            int total=0;
            for(int i=0;i<3;++i)
                if(rows[i].fn) total+=rows[i].fn(rows[i].n);
            return total;
        }
    )",
                           {"run"});
    CHECK(consumer.initializer == ir::none && consumer.functionCells.size() == 2);
    auto team = object("extern int a();extern int b();int decide(){return a()*100+b();}", {"decide"});
    std::array plan{LinkInstance{"team", &team, {{"a", {"first", "run"}}, {"b", {"second", "run"}}}},
                    LinkInstance{"first", &consumer, {{"add", {"left", "tick"}}}},
                    LinkInstance{"second", &consumer, {{"add", {"right", "tick"}}}},
                    LinkInstance{"left", &provider}, LinkInstance{"right", &provider}};
    for (auto level : {0u, 1u, 2u}) {
        auto linked = advcc::link(plan, {"team", "decide"}, level);
        CHECK(linked.initializer == ir::none && linked.functionCells.size() == 4);
        Instance vm(buildImage(linked, level != 0));
        CHECK(vm.initialize() && vm.run({}) && vm.result() == 505);
        CHECK(vm.run({}) && vm.result() == 808);
    }
}

void constantMethods() {
    auto source = object(R"(
        int discarded(){return 3;}
        int state;
        struct Value {
            int x;
            constexpr int inc(int n) const {return x+n;}
            constexpr int mul(int n) const {return x*n;}
            int tick(int n) const {return x+n+ ++state;}
        };
        using Rule = int(Value::*)(int) const;
        struct Row{int arg; Rule f;};
        constexpr Row rules[] = {{2,&Value::mul},{1,&Value::inc},{3,&Value::tick},{4,nullptr}};
        constexpr Value item{5};
        static_assert((item.*rules[0].f)(rules[1].arg)==5);
        int run(){
            int n=0;
            for(int i=0;i<4;++i)
                if(rules[i].f) n+=(item.*rules[i].f)(rules[i].arg);
            return n;
        }
    )",
                         {"run"});
    CHECK(source.initializer == ir::none && source.functionCells.size() == 3);
    auto team = object("extern int a();extern int b();int decide(){return a()*100+b();}", {"decide"});
    std::array plan{LinkInstance{"team", &team, {{"a", {"left", "run"}}, {"b", {"right", "run"}}}},
                    LinkInstance{"left", &source}, LinkInstance{"right", &source}};
    for (auto level : {0u, 1u, 2u}) {
        auto linked = advcc::link(plan, {"team", "decide"}, level);
        CHECK(linked.initializer == ir::none && linked.functionCells.size() == 6);
        Instance vm(buildImage(linked, level != 0));
        CHECK(vm.initialize() && vm.run({}) && vm.result() == 2525);
        CHECK(vm.run({}) && vm.result() == 2626);
    }
}

void adjustedMethods() {
    auto source = object(R"(
        int dead() {return 7;}
        struct X{int a=2;};
        struct Y{int b=5; int read()const{return b;}};
        struct D:X,Y{int total()const{return a+b;}};
        using F=int(D::*)()const;
        using G=int(Y::*)()const;
        F rules[]={&Y::read,nullptr};
        G other=static_cast<G>(&D::total);
        int go(){D d;return (d.*rules[0])()+(d.*other)();}
    )",
                         {"go"});
    CHECK(source.functionCells.size() == 2 && source.initializer == ir::none);
    auto team = object("extern int first();extern int second();int decide(){return first()*10+second();}",
                       {"decide"});
    std::array plan{LinkInstance{"team", &team, {{"first", {"a", "go"}}, {"second", {"b", "go"}}}},
                    LinkInstance{"a", &source}, LinkInstance{"b", &source}};
    for (auto level : {0u, 1u, 2u}) {
        auto compiled = advcc::link(plan, {"team", "decide"}, level);
        CHECK(compiled.initializer == ir::none && compiled.functionCells.size() == 4);
        for (std::size_t i = 0; i < 4; ++i) {
            auto raw = compiled.module.globals.at(compiled.functionCells[i]);
            CHECK((raw >> 32) == (i % 2 ? 0xffffffffu : 1u));
            CHECK(functionNumber(raw) > 0 && functionNumber(raw) <= compiled.module.functions.size());
        }
        Instance vm(buildImage(compiled, level != 0));
        CHECK(vm.initialize() && vm.run({}) && vm.result() == 132);
    }
}

void initializationPhases() {
    // The address and callback are visible to earlier dynamic initializers.
    // The extern declaration must not pull the definition of tail forward.
    const std::string source = R"(
        extern int tail;
        int value=42;
        int read();
        int snapshot=read();
        int* p=&value;
        int tailValue(){return snapshot/12;}
        int tail=tailValue();
        int twice(int n){return n*2;}
        int (*callback)(int)=twice;
        int read(){return p && callback ? callback(*p) : 0;}
        int decide(){return snapshot*100+tail;}
    )";
    auto unit = object(source, {"decide"});
    const std::array plan{LinkInstance{"one", &unit}};
    auto data = object("int marker=42; int table[3]={2,3,7};", {"table", "marker"});
    auto reader = object(R"(
        extern int table[3];
        extern int zMarker;
        int* middle=&table[1];
        int* end=table+3;
        int* copy=middle;
        int* changed=(++zMarker,&table[0]);
        int decide(){return (end-copy)*100+zMarker+*changed;}
    )",
                         {"decide"});
    // Only the load and the side effect stay dynamic.
    CHECK(reader.globalCells.size() == 1 && reader.pastEndCells.size() == 1);
    CHECK(reader.initializer != ir::none);
    // A later call or foreign write prevents even an earlier, individually
    // static element from being moved ahead of the rest of its array.
    auto mixed = object(R"(
        int n, effect;
        int* get(){ ++effect; return &n; }
        int* a[2]={&n, get()};
        int* b[2]={&n, (effect=7, &n)};
        int decide(){return effect + (a[0]==b[1]);}
    )",
                        {"decide"});
    CHECK(mixed.globalCells.empty() && mixed.initializer != ir::none);
    const std::array modules{
        LinkInstance{"use", &reader, {{"table", {"data", "table"}}, {"zMarker", {"data", "marker"}}}},
        LinkInstance{"data", &data}};
    for (auto level : {0u, 1u, 2u}) {
        CompileOptions opts;
        opts.optimization = level;
        Instance direct(buildImage(compile({"phases.cpp", source}, opts), level != 0));
        Instance linked(buildImage(advcc::link(plan, {"one", "decide"}, level), level != 0));
        Instance offsets(buildImage(advcc::link(modules, {"use", "decide"}, level), level != 0));
        for (auto* machine : {&direct, &linked, &offsets}) {
            CHECK(machine->initialize() && machine->run({}));
            CHECK(machine->result() == (machine == &offsets ? 245u : 8407u));
        }
    }
}

} // namespace

int main() {
    interfaces();
    sharedEnums();
    headerDeclarations();
    staticBindings();
    initializationPhases();
    constantPointers();
    staticLists();
    mutablePointers();
    constantInitialization();
    covariantResults();
    memberPointers();
    methodPointers();
    adjustedMethods();
    constantMethods();
    viewInterfaces();
    unionInterfaces();
    unionCallbacks();
    constantCallbacks();
    exportedCallbacks();
    referenceCallbacks();
    staticReferences();
    referenceMembers();
    exportOrder();
    callbackArguments();
    aliasComparisons();
    mixedRelocations();
    teamStrategy();
    importedCallbacks();
    std::cout << "advcc object and team checks passed\n";
}
