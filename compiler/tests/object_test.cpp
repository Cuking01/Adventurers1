#include "advcc/link.hpp"
#include "advcc/runtime.hpp"

#include <algorithm>
#include <array>
#include <iostream>
#include <map>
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

Object object(std::string source) {
    auto o = compileObject({"unit.cpp", std::move(source)});
    std::stringstream stream;
    writeObject(stream, o);
    return readObject(stream);
}

// Give duplicate IR fixtures independent external names, so relocation
// cases can test both private and shared address targets without rebuilding
// the same function bodies. Ordinary source links are tested separately.
Object variant(Object o, std::string prefix, const std::map<std::string, std::string>& names) {
    for (auto& s : o.symbols) {
        if (auto it = names.find(s.name); it != names.end())
            s.name = it->second;
        else if (!s.imported)
            s.name = prefix + "::" + s.name;
    }
    return o;
}

void externalTemplates() {
    auto check = [](const Object& client, const Object& impl) {
        const std::array only{client};
        const std::array plan{client, impl}, reverse{impl, client};
        const std::array libraries{Archive{{{"templates.o", impl}}, "templates.a"}};
        rejects([&] { advcc::link(only); }, "undefined reference");
        for (unsigned level : {0u, 1u, 2u}) {
            auto run = [level](const auto& units, std::span<const Archive> libs = {}) {
                Instance vm(buildImage(advcc::link(units, {"decide", level}, libs), level != 0));
                CHECK(vm.initialize() && vm.run({}) && vm.result() == 42);
            };
            run(plan);
            run(reverse);
            run(only, libraries);
        }
    };
    auto caller = object(R"(
        template<class T> T inc(T);
        int inc(int);
        template<int N> int add(int);
        int (*p)(int) = &inc<int>;
        int decide(){return p(add<2>(39));}
    )");
    auto source = object(R"(
        template<class T> T inc(T n){return n + 1;}
        template<int N> int add(int n){return n + N;}
        template unsigned inc<unsigned>(unsigned);
        template int add<5>(int);
        template int inc<int>(int);
        template int add<2>(int);
    )");
    check(caller, source);
    auto wrong = object("int inc(int n){return n+1;} int add(int n){return n+2;}");
    rejects([&] { advcc::link(std::array{caller, wrong}); }, "undefined reference");

    const std::string header = R"(
        template<class T> struct Score { int apply(T n) const {return n+1;} };
        template<class T> int twice(T n){return n+n;}
        extern template struct Score<int>;
        extern template int twice<int>(int);
    )";
    check(object(header + "int decide(){Score<int> s;return twice(s.apply(20));}"),
          object(header + "template struct Score<int>; template int twice<int>(int);"));
    const std::string autoResult = R"(
        struct Pair { int a, b; };
        template<class T> auto pair(T x){return Pair{x, x+1};}
        extern template auto pair<int>(int);
    )";
    check(object(autoResult + "int decide(){return pair(41).b;}"),
          object(autoResult + "template auto pair<int>(int);"));
    // The imported prototype does not require the primary body to
    // type-check for the selected specialization in the caller.
    auto imported = object("template<class T> int f(T x){return x.missing();}"
                           "extern template int f(int);int decide(){return f(42);}");
    CHECK(std::ranges::any_of(imported.symbols, [](auto& s) { return s.imported; }));
    const std::string specialized = R"(
        template<class T> int f(T);
        template<> int f(int);
        template<class T> int f(T t){return t.missing();}
        template<class T> struct A { int score(T t){return t.missing();} };
        template<> int A<int>::score(int);
    )";
    check(object(specialized + "int decide(){return A<int>().score(f(20));}"),
          object(specialized + "template<> int f<int>(int n){return n+1;}"
                               "template<> int A<int>::score(int n){return n+n;}"));
    const std::string tail = R"(
        template<class... A, class F> int apply(F fn, A... xs) { return fn(xs...); }
        struct Sum { int operator()(int x, int y) const {return x+y;} };
        struct Mul { int operator()(int x, int y) const {return x*y;} };
        extern template int apply<int, int>(Sum, int, int);
        extern template int apply<int, int>(Mul, int, int);
    )";
    check(object(tail + "int decide(){return apply(Sum{},5,7) + apply(Mul{},5,6);}"),
          object(tail + "template int apply<int, int>(Mul, int, int);"
                        "template int apply<int, int>(Sum, int, int);"));
    auto unused = object(header + "int decide(){return 42;}");
    CHECK(std::ranges::none_of(unused.symbols, [](auto& s) { return s.imported; }));
}

void roundObject() {
    auto obj = object("double decide(double x) { return __adv_round(x); }");
    std::stringstream encoded;
    writeObject(encoded, obj);
    const std::array plan{readObject(encoded)};
    for (auto level : {0u, 1u, 2u}) {
        Instance vm(buildImage(advcc::link(plan, {"decide", level}), level != 0));
        CHECK(vm.initialize() && vm.run(std::array{ir::Word{0xbfe0000000000000ULL}}));
        CHECK(vm.result() == 0xbff0000000000000ULL);
    }
    for (auto& f : obj.module.functions)
        for (auto& n : f.nodes)
            if (n.op == ir::Op::FRINT) n.data = 5;
    rejects([&] { writeObject(encoded, obj); });
}

void permutationObject() {
    // Ordinary objects precede optimization. Exercise IR created directly by
    // another frontend as well, including the non-compute tags in between.
    auto obj = object("unsigned decide(unsigned x) { return ~x; }");
    ir::Node* reverse = nullptr;
    for (auto& f : obj.module.functions)
        for (auto& n : f.nodes)
            if (n.op == ir::Op::NOT) reverse = &n;
    CHECK(reverse);
    reverse->op = ir::Op::GREV;
    reverse->data = 63;
    std::stringstream encoded;
    writeObject(encoded, obj);
    const std::array plan{readObject(encoded)};
    for (auto level : {0u, 1u, 2u}) {
        Instance vm(buildImage(advcc::link(plan, {"decide", level}), level != 0));
        CHECK(vm.initialize() && vm.run(std::array{ir::Word{1}}));
        CHECK(vm.result() == (ir::Word{1} << 63));
    }
    reverse->data = 64;
    rejects([&] { writeObject(encoded, obj); });
    reverse->op = ir::Op::JULE;
    reverse->data = 0;
    rejects([&] { writeObject(encoded, obj); });
}

void sharedEnums() {
    auto policy = object(R"(
        enum class Act {none = -1, hit, cast = 1 + 2, ult = cast};
        struct Bid {Act first, second;};
        Bid offer() {return {Act::none, Act::cast};}
    )");
    auto team = object(R"(
        enum class Act : int {none = -1, hit = 0, cast = 3, ult = 3};
        struct Bid {Act first, second;};
        extern Bid offer();
        int decide() {
            Bid b = offer();
            return b.first == Act::none && b.second == Act::ult ? 11 : 0;
        }
    )");
    std::array plan{team, policy};
    for (unsigned level : {0u, 1u, 2u}) {
        Instance state(buildImage(link(plan, {"decide", level}), level != 0));
        CHECK(state.initialize() && state.run({}) && state.result() == 11);
    }
}

void opaqueEnums() {
    auto caller = object(R"(
        namespace Game {enum class Act; struct Request {Act value;};}
        extern Game::Act initial;
        Game::Request choose(Game::Act);
        int decide() {return int(choose(initial).value);}
    )");
    auto provider = object(R"(
        namespace Game {enum class Act {step=40, cast=42}; struct Request {Act value;};}
        Game::Act initial=Game::Act::step;
        Game::Request choose(Game::Act a) {return {a==Game::Act::step?Game::Act::cast:a};}
    )");
    CHECK(caller.contracts.size() == 1 && caller.contracts[0].definition.empty());
    CHECK(provider.contracts.size() == 1 && !provider.contracts[0].definition.empty());
    auto conflict = object("namespace Game {enum class Act {step=40, cast=41};} int unused(){return 0;}");
    auto opaque = object("namespace Game {enum struct Act:int;}");
    const std::array plan{caller, provider}, reverse{provider, caller};
    const std::array alone{caller};
    const std::array library{Archive{{{"unused.o", conflict}, {"actions.o", provider}}, "actions.a"}};
    for (unsigned level : {0u, 1u, 2u}) {
        auto check = [level](auto&& units, std::span<const Archive> libraries = {}) {
            Instance vm(buildImage(link(units, {"decide", level}, libraries), level != 0));
            CHECK(vm.initialize() && vm.run({}) && vm.result() == 42);
        };
        check(plan);
        check(reverse);
        check(alone, library);
    }
    // The intervening declaration must not suppress a definition mismatch.
    for (auto& different : {conflict, object("namespace Game {enum class Act{};}"),
                            object("namespace Game {enum class Act {cast=42, step=40};}"),
                            object("namespace Game {enum class Act : unsigned;}"),
                            object("namespace Game {enum Act : int;}")}) {
        const std::array files{caller, provider, opaque, different};
        rejects([&] { advcc::link(files); }, "incompatible definition of 'enum Game::Act'");
    }
    const std::array unnamed{object("namespace {enum class Act{a};} int decide(){return 42;}"),
                             object("namespace {enum class Act{b};}")};
    advcc::link(unnamed);
    auto invalid = caller;
    std::stringstream encoded;
    invalid.contracts.push_back(caller.contracts.front());
    rejects([&] { writeObject(encoded, invalid); }, "duplicate type contract");
    invalid = caller;
    invalid.contracts[0].layout.clear();
    rejects([&] { writeObject(encoded, invalid); }, "invalid or duplicate type contract");
}

std::string bytes(const Image& image) {
    std::ostringstream out(std::ios::binary);
    writeImage(out, image);
    return out.str();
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
    )");
    const auto arbiter = object(R"(
        using U=unsigned long long;
        extern U left(U);
        extern U right(U);
        U decide(U x) {
            U a=left(x), b=right(a), c=left(b);
            return a*3+b*7+c*11;
        }
    )");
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
        const auto hero = object(source);
        for (bool shared : {false, true}) {
            std::vector<Object> plan{arbiter, data, variant(hero, "a", {{"step", "left"}}),
                                     variant(hero, "b",
                                             {{"step", "right"},
                                              {"pool", shared ? "pool" : "buffer"},
                                              {"convert", shared ? "convert" : "other"}})};
            if (!shared) plan.push_back(variant(data, "bank", {{"pool", "buffer"}, {"convert", "other"}}));
            for (auto level : {0u, 1u, 2u}) {
                auto program = advcc::link(plan, {"decide", level});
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

void importedCallbacks() {
    auto config = object("int amount=5; int transform(int n){return amount*n;}");
    auto rules = object(R"(
        extern int transform(int);
        extern int amount;
        int (*callback)(int) = transform;
        int* p = &amount;
        int decide(int n) { ++*p; return callback(n); }
    )");
    std::array plan{config, rules};
    for (auto level : {0u, 1u, 2u}) {
        Instance state(buildImage(link(plan, {"decide", level}), level != 0));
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
    )");
    CHECK(definitions.module.globals.size() == 5);
    CHECK(definitions.symbols.size() == 3 && definitions.symbols[2].cells == 3);
    for (const auto& symbol : definitions.symbols)
        CHECK(!symbol.imported);
    auto declaration = object("extern int table[]; extern int table[3]; extern int table[];");
    CHECK(declaration.symbols.empty());
    CHECK(declaration.module.globals.empty());
    rejects([] { object("extern int x; int x; int x;"); }, "redefinition");
    rejects([] { object("extern int x; double x=0;"); }, "conflicting declaration");
    rejects([] { object("extern int x; static int x;"); }, "conflicting declaration");
    rejects([] { object("extern int x[2]; int x[3];"); }, "conflicting declaration");
    CHECK(object("extern int x[];").symbols.empty());
}

void staticBindings() {
    // Both sides depend on the other. All address constants must be in
    // the image before any decisions, so there is no dynamic cycle.
    auto library = object(R"(
        extern int head(int);
        int values[3]={1,2,3};
        int inc(int x){return head(x)+1;}
    )");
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
    )");
    CHECK(caller.initializers.empty() && library.initializers.empty());
    CHECK(caller.functionCells.size() == 4 && caller.globalCells.size() == 2);
    const std::array plan{caller, library};
    for (auto level : {0u, 1u, 2u}) {
        auto linked = advcc::link(plan, {"decide", level});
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
    // A reference cycle does not affect the fixed order of initialization.
    auto dynamic = object(R"(
        extern int head(int);
        int initial(){return head(0);}
        int values[3]={initial(),2,3};
        int inc(int x){return head(x)+1;}
    )");
    auto cyclic = plan;
    cyclic[1] = dynamic;
    CHECK(advcc::link(cyclic).initializer != ir::none);
}

void constantPointers() {
    std::string api = R"(
        struct View { const int* first; const int* last; const char* name; int (*bonus)(int); };
    )";
    auto policy = object(api + R"(
        constexpr int table[] = {1,3,4,7};
        constexpr int plusOne(int n) { return n+1; }
        extern const View view; constexpr View view{table+1,table+4,"active",plusOne};
    )");
    CHECK(policy.initializers.empty());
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
    )");
    const std::array plan{team, variant(policy, "l", {{"view", "left"}}),
                          variant(policy, "r", {{"view", "right"}})};
    for (auto level : {0u, 1u, 2u}) {
        Instance vm(buildImage(advcc::link(plan, {"decide", level}), level != 0));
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
    )");
    CHECK(policy.initializers.empty());
    CHECK(policy.globalCells.size() == 4 && policy.pastEndCells.size() == 1);
    CHECK(policy.functionCells.size() == 1);
    auto team = object(R"(
        extern const int* left();
        extern const int* right();
        extern int a();
        extern int b();
        int decide(){return left()==right() ? -1 : a()+b();}
    )");
    const std::array plan{team, variant(policy, "l", {{"data", "left"}, {"score", "a"}}),
                          variant(policy, "r", {{"data", "right"}, {"score", "b"}})};
    for (auto level : {0u, 1u, 2u}) {
        Instance vm(buildImage(advcc::link(plan, {"decide", level}), level != 0));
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
    )");
    CHECK(book.initializers.empty());
    auto books = plan;
    books[1] = variant(book, "l", {{"data", "left"}, {"score", "a"}});
    books[2] = variant(book, "r", {{"data", "right"}, {"score", "b"}});
    for (auto level : {0u, 1u, 2u}) {
        Instance vm(buildImage(advcc::link(books, {"decide", level}), level != 0));
        CHECK(vm.initialize() && vm.run({}) && vm.result() == 32);
    }
    for (auto spec : {"constexpr", "constinit"}) {
        for (auto init : {" Plan p(1,Row{2,3});", " Plan p{1,pass({2,3})};", " Plan p=make();"})
            rejects(
                [&] {
                    object(aggregate +
                           "constexpr Row pass(Row r){return r;} constexpr Plan make(){return {1,{2,3}};}" +
                           spec + init);
                },
                "non-null pointer cannot escape");
    }
    auto unused = object(header + "constexpr Row row={2,3};static_assert(row.begin()[1]==3);");
    CHECK(unused.module.globals.empty() && unused.initializers.empty());
    // Copying a temporary list view must not promote its backing storage.
    for (auto spec : {"constexpr", "constinit"})
        rejects([&] { object(header + "constexpr Row bad(){return {2,3};}" + spec + " Row view=bad();"); },
                "non-null pointer cannot escape");
    rejects([&] { object(header + "constexpr Row pass(Row a){return a;} constinit Row copy=pass({3});"); },
            "non-null pointer cannot escape");
    rejects([&] { object(header + "constexpr auto p=Row{1,2}.begin();"); }, "non-null pointer cannot escape");
    rejects([&] { object(header + "int f(){constexpr Row view={1,2};return *view.begin();}"); },
            "non-null pointer cannot escape");
}

void mutablePointers() {
    auto bank = object("int cells[3]={11,20,31};");
    auto client = object(R"(
        extern int cells[3];
        struct View { int* middle; int* end; };
        constexpr View span{cells + 1, cells + 3};
        static_assert(span.end - span.middle == 2);
        int decide() { return ++*span.middle + span.end[-1]; }
    )");
    CHECK(client.initializers.empty());
    CHECK(client.globalCells.size() == 1 && client.pastEndCells.size() == 1);
    const std::array plan{client, bank};
    for (auto level : {0u, 1u, 2u}) {
        Instance vm(buildImage(advcc::link(plan, {"decide", level}), level != 0));
        CHECK(vm.initialize() && vm.run({}) && vm.result() == 52);
        CHECK(vm.run({}) && vm.result() == 53);
    }
}

void constantInitialization() {
    auto bank = object("constinit int table[2]={2,3}; int twice(int x){return 2*x;}");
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
    )");
    CHECK(client.initializers.empty() && bank.initializers.empty());
    CHECK(client.globalCells.size() == 3 && client.pastEndCells.size() == 1);
    CHECK(client.functionCells.size() == 1);
    CHECK(client.module.globals.size() == 8); // two import cells, four named cells, two statics, no guards
    const std::array plan{client, bank};
    for (auto level : {0u, 1u, 2u}) {
        Instance vm(buildImage(advcc::link(plan, {"decide", level}), level != 0));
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
    )");
    // Unit and Boss need the same result projection and share one adapter.
    int adapters = 0;
    for (const auto& fn : policy.module.functions)
        if (fn.name.starts_with("$covariant.")) ++adapters;
    CHECK(adapters == 1);
    auto team = object("extern int left(int);extern int right(int);"
                       "int decide(){return left(1)*100+right(3);}");
    const std::array plan{team, variant(policy, "l", {{"score", "left"}}),
                          variant(policy, "r", {{"score", "right"}})};
    for (auto level : {0u, 1u, 2u}) {
        Instance vm(buildImage(advcc::link(plan, {"decide", level}), level != 0));
        CHECK(vm.initialize() && vm.run({}) && vm.result() == 1311);
        CHECK(vm.run({}) && vm.result() == 1208);
    }
}

void memberPointers() {
    const std::string contract = "struct Bid { int slot; int score; };";
    auto provider = object(contract + R"(
        int Bid::*key = &Bid::score;
        int Bid::*select(bool score) { return score ? key : &Bid::slot; }
    )");
    auto caller = object(contract + R"(
        extern int Bid::*key;
        extern int Bid::*select(bool);
        int decide() {
            Bid bid{9, 42};
            bid.*key += bid.*select(false);
            return bid.*select(true);
        }
    )");
    CHECK(provider.globalCells.empty() && provider.functionCells.empty());
    const std::array modules{caller, provider};
    for (auto level : {0u, 1u, 2u}) {
        Instance machine(buildImage(advcc::link(modules, {"decide", level}), level != 0));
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
    )");
    CHECK(source.functionCells.size() == 1);
    CHECK(source.initializers.empty());
    auto team = object(api + R"(
        extern Op method;
        extern Op next();
        int decide() {
            Data node{41};
            return (node.*method)(1)+(node.*next())(3);
        }
    )");
    auto other =
        object("struct Data{int x; int read(int n){return n;}};int(Data::*method)(int)=&Data::read;");
    std::array plan{team, source};
    for (auto level : {0u, 1u, 2u}) {
        Instance vm(buildImage(advcc::link(plan, {"decide", level}), level != 0));
        CHECK(vm.initialize() && vm.run({}) && vm.result() == 86);
        CHECK(vm.run({}) && vm.result() == 86);
    }
    plan[1] = other;
    rejects([&] { advcc::link(plan); });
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
    )");
    CHECK(policy.initializers.empty() && policy.functionCells.size() == 1 && policy.globalCells.size() == 2);
    auto team = object("extern int a(int); extern int b(int); int decide(){return a(1)*100+b(2);}");
    std::array plan{team, variant(policy, "l", {{"run", "a"}}), variant(policy, "r", {{"run", "b"}})};
    for (auto level : {0u, 1u, 2u}) {
        auto linked = advcc::link(plan, {"decide", level});
        CHECK(linked.initializer == ir::none && linked.functionCells.size() == 2);
        Instance vm(buildImage(linked, level != 0));
        CHECK(vm.initialize() && vm.run({}) && vm.result() == 809);
        CHECK(vm.run({}) && vm.result() == 1517);
    }
    auto unused =
        object("constexpr int x=1;constexpr auto& a=x;constexpr const int& b=4;static_assert(a+b==5);");
    CHECK(unused.module.globals.empty() && unused.initializers.empty());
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
    )");
    CHECK(policy.initializers.empty() && policy.globalCells.size() == 5);
    auto team = object("extern int a(int); extern int b(int); int decide(){return a(0)*100+b(1);}");
    std::array plan{team, variant(policy, "l", {{"run", "a"}}), variant(policy, "r", {{"run", "b"}})};
    for (auto level : {0u, 1u, 2u}) {
        auto linked = advcc::link(plan, {"decide", level});
        CHECK(linked.initializer == ir::none);
        Instance vm(buildImage(linked, level != 0));
        CHECK(vm.initialize() && vm.run({}) && vm.result() == 3215);
        CHECK(vm.run({}) && vm.result() == 5218);
    }
}

void referenceCallbacks() {
    auto provider = object("int state; int apply(int x){state+=x;return state;}");
    auto rules = object(R"(
        using Rule = int(int);
        extern int add(int);
        struct Slot { int cost; Rule& run; };
        constexpr Slot slots[] = {{2, add}, {3, add}};
        constexpr auto bind(Rule& f) { return [f](int n){return f(n);}; }
        constexpr auto finish = bind(add);
        int step(int i){return finish(slots[i].run(slots[i].cost));}
    )");
    CHECK(rules.initializers.empty() && rules.functionCells.size() == 3);
    auto team = object("extern int a(int); extern int b(int); int decide(){return 100*a(0)+b(1);}");
    std::array plan{team, variant(rules, "l", {{"step", "a"}, {"add", "one"}}),
                    variant(rules, "r", {{"step", "b"}, {"add", "two"}}),
                    variant(provider, "first", {{"apply", "one"}}),
                    variant(provider, "second", {{"apply", "two"}})};
    for (auto level : {0u, 1u, 2u}) {
        auto linked = advcc::link(plan, {"decide", level});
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
        extern const Rule callback; constexpr Rule callback = boost;
    )");
    auto caller =
        object("using Rule=int(*)(int);extern const Rule callback; int decide(){return callback(8);}");
    CHECK(rules.initializers.empty() && rules.functionCells.size() == 1);
    std::array plan{caller, rules};
    for (auto level : {0u, 1u, 2u}) {
        Instance vm(buildImage(advcc::link(plan, {"decide", level}), level != 0));
        CHECK(vm.initialize() && vm.run({}) && vm.result() == 32);
    }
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
    )");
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
    )");
    std::array plan{team, variant(worker, "one", {{"all", "left"}, {"tail", "select"}}),
                    variant(worker, "two", {{"all", "right"}})};
    for (auto level : {0u, 1u, 2u}) {
        Instance vm(buildImage(advcc::link(plan, {"decide", level}), level != 0));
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
    )");
    auto team = object(api + R"(
        extern Pick select(int);
        extern Pick last;
        int decide() {
            Pick p=select(last.slot++);
            return p.range[0]+p.range[1]+p.range[2];
        }
    )");
    std::array plan{team, rules};
    for (auto level : {0u, 1u, 2u}) {
        Instance vm(buildImage(advcc::link(plan, {"decide", level}), level != 0));
        CHECK(vm.initialize() && vm.run({}) && vm.result() == 37);
        CHECK(vm.run({}) && vm.result() == 49);
    }
}

void unionCallbacks() {
    auto provider = object("int n; int tick(int x){n+=x;return n;}");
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
    )");
    CHECK(consumer.initializers.empty() && consumer.functionCells.size() == 2);
    CHECK(consumer.globalCells.size() == 1);
    auto team = object("extern int a();extern int b();int decide(){return a()*1000+b();}");
    std::array plan{team, variant(consumer, "l", {{"run", "a"}, {"add", "one"}}),
                    variant(consumer, "r", {{"run", "b"}, {"add", "two"}}),
                    variant(provider, "first", {{"tick", "one"}}),
                    variant(provider, "second", {{"tick", "two"}})};
    for (auto level : {0u, 1u, 2u}) {
        auto linked = advcc::link(plan, {"decide", level});
        CHECK(linked.initializer == ir::none && linked.functionCells.size() == 4);
        Instance vm(buildImage(linked, level != 0));
        CHECK(vm.initialize() && vm.run({}) && vm.result() == 108108);
        CHECK(vm.run({}) && vm.result() == 115115);
    }
}

void constantCallbacks() {
    auto provider = object("int state; int tick(int n){state+=n;return state;}");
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
    )");
    CHECK(consumer.initializers.empty() && consumer.functionCells.size() == 2);
    auto team = object("extern int a();extern int b();int decide(){return a()*100+b();}");
    std::array plan{team, variant(consumer, "l", {{"run", "a"}, {"add", "one"}}),
                    variant(consumer, "r", {{"run", "b"}, {"add", "two"}}),
                    variant(provider, "first", {{"tick", "one"}}),
                    variant(provider, "second", {{"tick", "two"}})};
    for (auto level : {0u, 1u, 2u}) {
        auto linked = advcc::link(plan, {"decide", level});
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
    )");
    CHECK(source.initializers.empty() && source.functionCells.size() == 3);
    auto team = object("extern int a();extern int b();int decide(){return a()*100+b();}");
    std::array plan{team, variant(source, "l", {{"run", "a"}}), variant(source, "r", {{"run", "b"}})};
    for (auto level : {0u, 1u, 2u}) {
        auto linked = advcc::link(plan, {"decide", level});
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
    )");
    CHECK(source.functionCells.size() == 2 && source.initializers.empty());
    auto team = object("extern int first();extern int second();int decide(){return first()*10+second();}");
    std::array plan{team, variant(source, "l", {{"go", "first"}}), variant(source, "r", {{"go", "second"}})};
    for (auto level : {0u, 1u, 2u}) {
        auto compiled = advcc::link(plan, {"decide", level});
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
    auto unit = object(source);
    const std::array plan{unit};
    auto data = object("int marker=42; int table[3]={2,3,7};");
    auto reader = object(R"(
        extern int table[3];
        extern int marker;
        int* middle=&table[1];
        int* end=table+3;
        int* copy=middle;
        int* changed=(++marker,&table[0]);
        int decide(){return (end-copy)*100+marker+*changed;}
    )");
    // Only the load and the side effect stay dynamic.
    CHECK(reader.globalCells.size() == 1 && reader.pastEndCells.size() == 1);
    CHECK(!reader.initializers.empty());
    // A later call or foreign write prevents even an earlier, individually
    // static element from being moved ahead of the rest of its array.
    auto mixed = object(R"(
        int n, effect;
        int* get(){ ++effect; return &n; }
        int* a[2]={&n, get()};
        int* b[2]={&n, (effect=7, &n)};
        int decide(){return effect + (a[0]==b[1]);}
    )");
    CHECK(mixed.globalCells.empty() && !mixed.initializers.empty());
    const std::array modules{reader, data};
    for (auto level : {0u, 1u, 2u}) {
        CompileOptions opts;
        opts.optimization = level;
        Instance direct(buildImage(compile({"phases.cpp", source}, opts), level != 0));
        Instance linked(buildImage(advcc::link(plan, {"decide", level}), level != 0));
        Instance offsets(buildImage(advcc::link(modules, {"decide", level}), level != 0));
        for (auto* machine : {&direct, &linked, &offsets}) {
            CHECK(machine->initialize() && machine->run({}));
            CHECK(machine->result() == (machine == &offsets ? 245u : 8407u));
        }
    }
}

} // namespace

int main() {
    externalTemplates();

    permutationObject();
    roundObject();
    sharedEnums();
    opaqueEnums();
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

    mixedRelocations();

    importedCallbacks();
    std::cout << "advcc object and team checks passed\n";
}
