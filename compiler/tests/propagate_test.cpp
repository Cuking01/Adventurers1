#include "advcc/analysis.hpp"
#include "advcc/image.hpp"
#include "advcc/link.hpp"

#include <algorithm>
#include <array>
#include <iostream>
#include <random>
#include <stdexcept>
#include <string_view>

using namespace advcc;
using namespace advcc::ir;
namespace vm = adventure::vm;

#define CHECK(expr)                                                                                          \
    do {                                                                                                     \
        if (!(expr)) throw std::runtime_error(std::string("line ") + std::to_string(__LINE__) + ": " #expr); \
    } while (false)

namespace {
Compilation script(std::string body, bool closed = true, std::vector<System> systems = {}) {
    CompileOptions options;
    options.optimization = closed ? 2 : 0;
    options.systems = std::move(systems);
    auto result = compile({"strategy.cpp", "using U=unsigned long long;\n" + body}, options);
    if (!closed) {
        result.passes = optimize(result.module, 2);
        pruneFunctions(result);
    }
    verify(result.module);
    return result;
}

Id find(const Compilation& c, std::string_view name) {
    const auto& fs = c.module.functions;
    auto f = std::ranges::find(fs, name, &Function::name);
    CHECK(f != fs.end());
    return Id(f - fs.begin());
}

std::size_t arity(const Compilation& c, std::string_view name) {
    return c.module.functions[find(c, name)].blocks[0].parameters.size();
}

bool reports(const Compilation& c, std::string_view name) {
    return std::ranges::find(c.passes, name, &PassReport::pass) != c.passes.end();
}

bool indirect(const Compilation& c, std::string_view name) {
    const auto& f = c.module.functions[find(c, name)];
    CFG cfg(f);
    for (Id b : cfg.order)
        for (Id id : f.blocks[b].code)
            if (f.nodes[id].kind == Kind::callIndirect) return true;
    return false;
}

void dispatch() {
    const std::string source = R"(
        using Rate=U (*)(U,U);
        U score(U x,U y){return x*23+y*17;}
        U pick(Rate rate,U key,U x,U y){
            U best=0;
            for (U i=0;i<6;++i) {
                U cost=rate((x>>(i*8))&255,(y>>(i*8))&255);
                if(key==1) cost=(cost*7)^(x+31);else cost=cost*17+y;
                if(cost>best) best=cost;
            }
            return best;
        }
        U decide(U x,U y){return pick(score,1,x,y)+pick(score,1,y,x);}
    )";
    auto open = script(source, false), closed = script(source);
    CHECK(arity(open, "pick") == 4 && indirect(open, "pick") && !reports(open, "arguments"));
    CHECK(arity(closed, "pick") == 2 && !indirect(closed, "pick") && reports(closed, "direct"));
    CHECK(arity(open, "score") == 2 && arity(closed, "decide") == 2);
    CHECK(reports(closed, "callback-inline") && !reports(open, "callback-inline"));
    CHECK(std::ranges::find(closed.module.functions, "score", &Function::name) ==
          closed.module.functions.end());
    auto a = lower(open.module), b = lower(closed.module);
    CHECK(b.code.size() < a.code.size());
    vm::Machine before(a), after(b);
    // Public IR optimization must still allow an independent entry with
    // different parameter values, including the other selection rule.
    a.entry = find(open, "pick");
    vm::Machine external(a);
    auto pick = [](Word key, Word x, Word y) {
        Word best = 0;
        for (unsigned shift = 0; shift < 48; shift += 8) {
            Word cost = ((x >> shift) & 255) * 23 + ((y >> shift) & 255) * 17;
            best = std::max(best, key == 1 ? (cost * 7) ^ (x + 31) : cost * 17 + y);
        }
        return best;
    };
    std::mt19937_64 rng(99394);
    for (unsigned i = 0; i < 128; ++i) {
        Word x = rng(), y = rng();
        before.entryFrame()[1] = after.entryFrame()[1] = x;
        before.entryFrame()[2] = after.entryFrame()[2] = y;
        auto r = before.execute(), s = after.execute();
        CHECK(r && s && s.remaining > r.remaining);
        auto expected = pick(1, x, y) + pick(1, y, x);
        CHECK(before.entryFrame()[0] == expected && after.entryFrame()[0] == expected);
        external.entryFrame()[1] = find(open, "score") + 1;
        external.entryFrame()[2] = 2;
        external.entryFrame()[3] = x;
        external.entryFrame()[4] = y;
        CHECK(external.execute() && external.entryFrame()[0] == pick(2, x, y));
    }
}

void callbackLoads() {
    // The incoming pointer can alias the global modified before the call.
    // The load can also fault and must precede the next write.
    const std::string source = R"(
        using Rate=U (*)(const U*,U);
        U trace=0;
        U score(const U* p,U x){return *p*31+x;}
        U pick(Rate rate,const U* p,U x){
            U sum=0;
            for(U i=0;i<5;++i){
                trace=x+i;
                U cost=rate(p,x);
                trace^=cost;
                if(cost&1) sum+=trace;
                else sum^=cost;
            }
            return sum;
        }
        U decide(const U* p,U x){
            U a=pick(score,p,x);
            U b=pick(score,p,x+1);
            return a+b+trace;
        }
    )";
    auto open = script(source, false), closed = script(source);
    CHECK(reports(closed, "callback-inline") && closed.module.globals.size() == 1);
    auto pick = [](Word x, Word& trace) {
        Word sum = 0;
        for (Word i = 0; i < 5; ++i) {
            trace = x + i;
            Word cost = trace * 31 + x;
            trace ^= cost;
            if (cost & 1)
                sum += trace;
            else
                sum ^= cost;
        }
        return sum;
    };
    for (const auto* c : {&open, &closed}) {
        vm::Machine machine(lower(c->module));
        auto frame = machine.entryFrame();
        for (Word x : {Word(0), Word(31), Word(1) << 63, ~Word(0)}) {
            Word trace = 0;
            Word a = pick(x, trace), b = pick(x + 1, trace);
            frame[1] = 1;
            frame[2] = x;
            CHECK(machine.execute() && frame[0] == a + b + trace && machine.memory()[1] == trace);
            frame[1] = ~Word(0);
            CHECK(machine.execute().fault == vm::Fault::address && machine.memory()[1] == x);
        }
    }
}

void callbackLimits() {
    // Force specialization at the closed stage. Repeating a larger leaf
    // would increase code size. A tiny leaf still consumes work per site.
    const std::string prefix = R"(
        using Rate=U (*)(U,U);
        U trace=0;
        U pick(Rate rate,U x,U y){
    )";
    auto make = [&](std::string body, unsigned count, bool retained = false) {
        std::string source = prefix;
        for (unsigned i = 0; i < count; ++i)
            source += "x=rate(x,y);";
        if (count == 1)
            for (unsigned i = 0; i < 24; ++i)
                source += "x=x*5+y;";
        source += "return x;} U score(U x,U y){" + body + "}";
        if (retained) source += " Rate saved=score;";
        return script(source + R"(
            U decide(U x,U y){
                U first=pick(score,x,y);
                U second=pick(score,y,x);
                return first+second+trace;
            }
        )");
    };
    const std::string large = "x=x*31+y; x^=x>>5; x=x*13+y; return x^(x>>7);";
    auto one = make(large, 1), repeated = make(large, 48), saved = make(large, 1, true);
    CHECK(reports(one, "callback-inline"));
    CHECK(!saved.functionCells.empty() && arity(saved, "score") == 2);
    CHECK(functionNumber(saved.module.globals[saved.functionCells.front()]) == find(saved, "score") + 1);
    for (const auto* c : {&repeated, &saved}) {
        CHECK(reports(*c, "direct") && !reports(*c, "callback-inline"));
    }
    auto small = make("return x+y;", 48);
    CHECK(reports(small, "callback-inline") && arity(small, "score") == 2);
    auto run = [](const Compilation& c) {
        vm::Machine machine(lower(c.module));
        machine.entryFrame()[1] = 23;
        machine.entryFrame()[2] = 17;
        CHECK(machine.execute());
        return machine.entryFrame()[0];
    };
    auto fold = [](Word x, Word y) {
        for (int i = 0; i < 24; ++i)
            x = x * 5 + y;
        return x;
    };
    auto iterate = [](Word x, Word y, unsigned count) {
        while (count--) {
            x = x * 31 + y;
            x ^= x >> 5;
            x = x * 13 + y;
            x ^= x >> 7;
        }
        return x;
    };
    const auto expected = fold(iterate(23, 17, 1), 17) + fold(iterate(17, 23, 1), 23);
    CHECK(run(one) == expected && run(saved) == expected);
    CHECK(run(repeated) == iterate(23, 17, 48) + iterate(17, 23, 48));
    CHECK(run(small) == 49 * (23 + 17));
    auto effect = make("trace+=x;return x+y;", 1), divide = make("return x/y;", 1);
    for (const auto* c : {&effect, &divide})
        CHECK(reports(*c, "direct") && !reports(*c, "callback-inline"));
    CHECK(run(effect) == fold(40, 17) + fold(40, 23) + 40);
    CHECK(run(divide) == fold(1, 17) + fold(0, 23));
}

void recursion() {
    const std::string helpers = R"(
        U odd(U,U,U);
        U even(U mode,U n,U value) {
            if (!n) return value;
            U x=odd(n-1,value*7,mode);
            return mode==13 ? x+value : x^value;
        }
        U odd(U n,U value,U mode) {
            if (!n) return value;
            U x=even(mode,n-1,value+5);
            return mode==13 ? x*value : x-value;
        }
    )";
    auto fixed = script(helpers + "U decide(U n,U x){return even(13,n,x);}");
    CHECK(arity(fixed, "even") == 2 && arity(fixed, "odd") == 2);
    // A second seed reaches a different vertex of the same cycle.
    auto mixed = script(helpers + "U decide(U n,U x){return even(13,n,x) ^ odd(n,x,14);}");
    CHECK(arity(mixed, "even") == 3 && arity(mixed, "odd") == 3);
    auto run = [](auto&& self, bool even, Word mode, Word n, Word val) -> Word {
        if (!n) return val;
        Word x = self(self, !even, mode, n - 1, even ? val * 7 : val + 5);
        if (even) return mode == 13 ? x + val : x ^ val;
        return mode == 13 ? x * val : x - val;
    };
    vm::Machine a(lower(fixed.module)), b(lower(mixed.module));
    for (Word n = 0; n < 64; ++n) {
        Word x = n * 19 + 3;
        a.entryFrame()[1] = b.entryFrame()[1] = n;
        a.entryFrame()[2] = b.entryFrame()[2] = x;
        CHECK(a.execute() && b.execute());
        auto expected = run(run, true, 13, n, x);
        CHECK(a.entryFrame()[0] == expected);
        CHECK(b.entryFrame()[0] == (expected ^ run(run, false, 14, n, x)));
    }
}

void closedTail() {
    const std::string callback = R"(
        using Rate=U (*)(U,U);
        U rate(U x,U n){return x*31+n;}
        U walk(U x,U n,Rate cb){
            if(!n) return x;
            return walk(cb(x,n),n-1,cb);
        }
        U decide(U x,U n){return walk(x,n,rate);}
    )";
    const std::string member = R"(
        struct Rule {
            U tax, gain;
            U step(U x,U n) const {return gain*x+(n^tax);}
            U walk(U x,U n) const {
                if(!n) return x;
                return walk(step(x,n),n-1);
            }
        };
        Rule rule{3,7};
        U decide(U x,U n){++rule.gain; return rule.walk(x,n);}
    )";
    for (const auto* source : {&callback, &member}) {
        const bool dispatch = source == &callback;
        // Only the closed pass can show that the extra argument is a
        // known function or a symbolic global address. Its contents can
        // still change between invocations.
        auto open = script(*source, false), fixed = script(*source);
        CHECK(!reports(open, "tail") && reports(fixed, "tail"));
        if (dispatch) CHECK(indirect(open, "walk") && !indirect(fixed, "walk"));
        vm::Machine a(lower(open.module)), b(lower(fixed.module), {.words = 32});
        if (open.initializer != none) CHECK(a.invoke(open.initializer, 100000));
        if (fixed.initializer != none) CHECK(b.invoke(fixed.initializer, 100000));
        Word gain = 7;
        for (Word i = 0; i <= 128; ++i) {
            Word n = i == 128 ? 4000 : i;
            Word x = i * 37 + 3;
            a.entryFrame()[1] = b.entryFrame()[1] = x;
            a.entryFrame()[2] = b.entryFrame()[2] = n;
            ++gain;
            for (Word j = n; j; --j)
                x = dispatch ? x * 31 + j : x * gain + (j ^ 3);
            CHECK(b.execute() && b.entryFrame()[0] == x);
            if (n < 128) CHECK(a.execute() && a.entryFrame()[0] == x);
        }
    }
}

void exposedFunctions() {
    const std::string policy = R"(
        using Rule=U (*)(U,U);
        U rate(U mode,U x) {
            for(U i=0;i<8;++i) x=x*3+i+mode;
            return mode==1 ? x : x^12345;
        }
    )";
    const std::string calls = "return rate(1,x) + rate(1,x+1);}";
    auto table = script(policy + "Rule saved=rate; U decide(U x){" + calls);
    auto address = script(policy + "Rule saved; U decide(U x){saved=rate;" + calls);
    CHECK(!table.functionCells.empty() && address.functionCells.empty());
    for (auto* c : {&table, &address}) {
        CHECK(arity(*c, "rate") == 2);
        auto program = lower(c->module);
        program.entry = find(*c, "rate");
        vm::Machine machine(std::move(program));
        Word x = 5;
        machine.entryFrame()[1] = 2;
        machine.entryFrame()[2] = x;
        for (Word i = 0; i < 8; ++i)
            x = x * 3 + i + 2;
        CHECK(machine.execute() && machine.entryFrame()[0] == (x ^ 12345));
    }
    // A mutable pointer loaded from memory remains an indirect call. Even
    // unrelated private signatures are preserved if a target is opaque.
    auto dynamic = script(policy + R"(
        U other(U x,U y){return x+y;}
        Rule op=other;
        U decide(U x){
            U prior=op(1,x);
            op=other;
            return prior+rate(1,x)+rate(1,x+1);
        }
    )");
    CHECK(arity(dynamic, "rate") == 2 && indirect(dynamic, "decide"));
}

void mutableData() {
    auto linked = script(R"(
        struct Table{U weights[4];U key;};
        Table config={{3,5,7,11},13};
        U score(const Table& table,U x){
            U score=table.key;
            for(U i=0;i<4;++i){
                score=score*table.weights[i]+(x&15);
                x>>=4;
            }
            return score;
        }
        U decide(U x,U y){
            U a=score(config,x);
            config.key+=x;
            config.weights[y&3]^=y;
            return a+score(config,y);
        }
    )");
    CHECK(arity(linked, "score") == 1);
    vm::Machine m(lower(linked.module));
    if (linked.initializer != none) CHECK(m.invoke(linked.initializer, 100000));
    std::array<Word, 4> weights{3, 5, 7, 11};
    Word key = 13;
    auto score = [&](Word x) {
        Word result = key;
        for (auto w : weights) {
            result = result * w + (x & 15);
            x >>= 4;
        }
        return result;
    };
    std::mt19937_64 rng(29583);
    for (int i = 0; i < 128; ++i) {
        Word x = rng(), y = rng();
        Word first = score(x);
        key += x;
        weights[y & 3] ^= y;
        m.entryFrame()[1] = x;
        m.entryFrame()[2] = y;
        CHECK(m.execute() && m.entryFrame()[0] == first + score(y));
    }
}

void sideEffects() {
    const std::string source = R"(
        extern U signal(U*);
        U observed;
        U audit(U tag,U* ptr,U value){
            for(U i=0;i<7;++i)value=value*7+i;
            *ptr=value;
            U cost=signal(ptr);
            *ptr+=cost;
            return *ptr+99/(tag-7);
        }
        U decide(U x){
            U first=audit(7,&observed,x);
            return first+audit(7,&observed,x+1);
        }
    )";
    for (bool closed : {false, true}) {
        auto c = script(source, closed, {{"signal", {Type::pointer}, Type::u64}});
        CHECK(arity(c, "audit") == (closed ? 1u : 3u));
        for (bool ok : {false, true}) {
            Word count = 0, address = 0, seen = 0;
            vm::Machine* running = nullptr;
            vm::SystemCall call{1, 1, 1, [&](auto in, auto out) {
                                    ++count;
                                    address = in[0];
                                    seen = running->memory()[1];
                                    out[0] = 13;
                                    return ok;
                                }};
            vm::Machine m(lower(c.module), {}, {call});
            running = &m;
            m.entryFrame()[1] = 0;
            auto r = m.execute();
            CHECK(r.fault == (ok ? vm::Fault::divideByZero : vm::Fault::system));
            CHECK(count == 1 && address == 1 && seen == 22875);
            CHECK(m.memory()[1] == seen + (ok ? 13 : 0));
        }
    }
}

void signedZero() {
    auto linked = script(R"(
        double drift(double sign,U n) {
            for(U i=0;i<n;++i) sign*=2.0;
            if(n==3) sign*=3.0;
            return sign;
        }
        double decide(U n) {
            double pos=drift(0.0,n);
            double neg=drift(-0.0,n);
            return (n&1) ? neg : pos;
        }
    )");
    CHECK(arity(linked, "drift") == 2);
    vm::Machine m(lower(linked.module));
    for (Word n = 0; n < 8; ++n) {
        m.entryFrame()[1] = n;
        CHECK(m.execute() && m.entryFrame()[0] == ((n & 1) << 63));
    }
}

void linkedCallback() {
    // The VM accepts any one-cell argument. Only an exact IR signature
    // allows conversion from CALLR to a direct call.
    for (Type input : {Type::u64, Type::i64}) {
        Object team, library;
        auto& symbol = team.module.functions.emplace_back("import", Type::u64);
        symbol.parameter(0, Type::pointer);
        symbol.parameter(0, Type::u64);
        symbol.blocks[0].end = {End::trap, symbol.constant(0, 1)};
        auto& rate = team.module.functions.emplace_back("rate", Type::u64);
        auto value = rate.parameter(0, input);
        rate.ret(0, rate.compute(0, Op::MOV, Type::u64, {value}));
        auto& entry = team.module.functions.emplace_back("decide", Type::u64);
        auto x = entry.parameter(0, Type::u64);
        auto pc = entry.emit(0, {Kind::function, Type::pointer, 1});
        auto a = entry.emit(0, {Kind::call, Type::u64, 0, {pc, x}});
        entry.ret(0, entry.emit(0, {Kind::call, Type::u64, 0, {pc, a}}));
        team.symbols = {{"score", SymbolKind::function, 0, 0, "U(F,U)", true},
                        {"decide", SymbolKind::function, 2, 0, "U(U)"}};

        auto& f = library.module.functions.emplace_back("score", Type::u64);
        auto cb = f.parameter(0, Type::pointer);
        auto v = f.parameter(0, Type::u64);
        for (Word j = 0; j < 24; ++j)
            v = f.compute(0, Op::IMAD, Type::u64,
                          {v, f.constant(0, 5, Type::u64), f.constant(0, j, Type::u64)});
        f.ret(0, f.emit(0, {Kind::callIndirect, Type::u64, 0, {cb, v}}));
        library.symbols = {{"score", SymbolKind::function, 0, 0, "U(F,U)"}};
        const std::array plan{LinkInstance{"team", &team, {{"score", {"lib", "score"}}}},
                              LinkInstance{"lib", &library}};
        for (unsigned level : {2u, 0u, 1u}) {
            auto c = advcc::link(plan, {"team", "decide"}, level);
            CHECK(arity(c, "lib::score") == (level == 2 ? 1u : 2u));
            CHECK(indirect(c, "lib::score") == (level != 2 || input != Type::u64));
            CHECK(reports(c, "callback-inline") == (level == 2 && input == Type::u64));
            vm::Machine m(lower(c.module, level != 0));
            Word expected = 73;
            m.entryFrame()[1] = expected;
            for (int pass = 0; pass < 2; ++pass)
                for (Word j = 0; j < 24; ++j)
                    expected = expected * 5 + j;
            CHECK(m.execute() && m.entryFrame()[0] == expected);
        }
        CHECK(f.blocks[0].parameters.size() == 2);
    }
}
} // namespace

int main() {
    dispatch();
    callbackLoads();
    callbackLimits();
    recursion();
    closedTail();
    exposedFunctions();
    mutableData();
    sideEffects();
    signedZero();
    linkedCallback();
    std::cout << "Closed-program argument propagation checks passed\n";
}
