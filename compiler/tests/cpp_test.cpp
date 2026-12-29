#include "advcc/image.hpp"
#include "sys_probe.hpp"

#include <iostream>
#include <stdexcept>

using namespace advcc;
namespace vm = adventure::vm;
namespace {
#define CHECK(expr)                                                                                          \
    do {                                                                                                     \
        if (!(expr)) throw std::runtime_error(std::string("line ") + std::to_string(__LINE__) + ": " #expr); \
    } while (false)
using ir::Type;
using vm::Word;

void check(const char* code, std::int64_t expected) {
    for (auto level : {0u, 1u, 2u}) {
        CompileOptions options;
        options.optimization = level;
        auto compilation = compile({"test.cpp", code}, options);
        auto image = buildImage(compilation, level != 0);
        vm::Machine machine(std::move(image.program));
        if (image.initializer != ir::none) CHECK(machine.invoke(image.initializer, 100000));
        CHECK(machine.execute());
        CHECK(machine.entryFrame()[0] == Word(expected));
    }
}

void reject(std::string source, std::string_view expected) {
    try {
        (void)compile({"bad.cpp", std::move(source)});
    } catch (const Error& e) {
        CHECK(e.location.file == "bad.cpp");
        if (std::string_view(e.what()).find(expected) == std::string_view::npos)
            throw std::runtime_error("expected diagnostic containing '" + std::string(expected) + "', got '" +
                                     e.what() + "'");
        return;
    }
    throw std::runtime_error("expected a diagnostic: " + std::string(expected));
}

// These examples rely on the dialect's sequencing rules. ISO C++ permits
// other argument orders, so native compilers are not a reference for them.
void sequencing() {
    check(R"cpp(
        int trace;
        int take(int value) { trace = trace * 10 + value; return value; }
        int combine(int a, int b, int c) { return a + 2 * b + 3 * c; }
        int main() { int z = combine(take(1), take(2), take(3)); return 100 * trace + z; }
    )cpp",
          12314);
    check(R"cpp(
        int read(int a, int b) { return a * 10 + b; }
        int read(double a, double b) { return -1; }
        template<class T> int both(T a, T b) { return a * 10 + b; }
        int main() {
            int x = 2;
            int a = read(x, ++x);
            int b = both(x, ++x);
            auto pair = [](auto a, auto b) { return a * 10 + b; };
            int c = pair(x, ++x);
            return a * 10000 + b * 100 + c;
        }
    )cpp",
          233445);
    check(R"cpp(
        int trace;
        struct Counter {
            int n;
            Counter(int value) : n(value) {}
            Counter(const Counter& x) : n(x.n) { trace = trace * 10 + n; }
        };
        int bump(Counter& c) { trace = trace * 10 + 8; return ++c.n; }
        int pack(Counter a, int b) { return 10 * a.n + b; }
        int main() {
            Counter x(5);
            int y = pack(x, bump(x));
            return trace * 100 + y;
        }
    )cpp",
          5856);
    check(R"cpp(
        struct Pair {
            int n;
            Pair(int x, int y) : n(x * 10 + y) {}
        };
        int main() {
            int x = 4;
            Pair a{x, ++x};
            Pair b(x, ++x);
            return a.n * 100 + b.n;
        }
    )cpp",
          4556);
    check(R"cpp(
        int sample(const int& x, int y) { return x * 10 + y; }
        int main() { int x = 1; return sample(x, ++x); }
    )cpp",
          22);
}

void conditions() {
    // GCC 13 and Clang 18 disagree on these cast chains. A direct cast
    // followed by member access preserves lifetime. Pointer indirection
    // breaks the chain even when the address itself remains unchanged.
    check(R"cpp(
        int live;
        struct Token {
            int n = 6;
            Token() { ++live; }
            ~Token() { --live; }
        };
        int select(bool yes) {
            const auto& x = (yes ? static_cast<Token&&>(Token{})
                                 : static_cast<Token&&>(Token{})).n;
            if (live != 1) return -1;
            const auto& y = *&static_cast<const int&>(Token{}.n);
            if (live != 1) return -2;
            return x;
        }
        int main() {
            int a = select(false);
            int b = select(true);
            return live ? -3 : a + b;
        }
    )cpp",
          12);
    // The for update belongs inside the implicit while body. GCC 13 drops
    // the condition object too soon, so test this ordering here separately.
    check(R"cpp(
        int live = 0;
        struct Guard {
            Guard() { ++live; }
            ~Guard() { --live; }
            explicit operator bool() const { return true; }
        };
        int main() {
            int n = 0, seen = 0;
            for (; Guard gate{}; seen = live) {
                if (n++) break;
                continue;
            }
            return seen * 10 + live;
        }
    )cpp",
          10);
    reject("int main(){if(int x) return 1;}", "requires");
    reject("int main(){while(int x(1)) break;}", "requires");
    reject("int main(){switch(int a=1,b=2){}}", "single condition variable");
    reject("int main(){if(int a[1]={1}) return 1;}", "invalid condition");
    reject("int main(){if(static int x=1) return x;}", "invalid condition");
    reject("int main(){if(int i=1; int i=2) return i;}", "redeclaration");
    reject("int main(){for(int i=1; int i=2; ) break;}", "redeclaration");
    reject("int main(){while(int x=1){int x=2;}}", "redeclaration");
    reject("int main(){int a[1]; for(int i=0; int i:a) {}}", "redeclaration");
    reject("int main(){if(int i=1){} return i;}", "undeclared");
}

void captures() {
    // The dialect gives closure fields a deterministic order. C++17 does
    // not guarantee the same order for independent capture initializers.
    check(R"cpp(
        struct Value { int n; };
        int main() {
            Value v{3};
            auto read = [v, saved = ++v.n] { return v.n * 10 + saved; };
            return read() * 10 + v.n;
        }
    )cpp",
          344);
    check(R"cpp(
        int trace = 0;
        struct Token {
            int n;
            Token(int x) : n(x) {}
            Token(const Token& from) : n(from.n) { trace = trace * 10 + n; }
            ~Token() { trace = trace * 10 + n; }
        };
        int main() {
            Token a{1}, b{2}, c{3};
            {
                auto read = [=, first = b] { return c.n + first.n + a.n + c.n; };
                if (read() != 9 || trace != 231) return -1;
            }
            return trace;
        }
    )cpp",
          231132);
    reject("int main(){int x=1; auto f=[x,&x]{return x;};}", "duplicate lambda capture");
    reject("int main(){int x=1; auto f=[=,x]{return x;};}", "duplicates the capture default");
    reject("int main(){int x=1; auto f=[&, &x]{return x;};}", "duplicates the capture default");
    reject("int main(){auto f=[x=1](int x){return x;};}", "conflicts");
    reject("int main(){auto f=[&x=1]{return x;};}", "requires an lvalue");
    reject("int main(){auto f=[this]{return 1;};}", "outside a member");
    reject("int x; int main(){auto f=[x]{return x;};}", "automatic variable");
    reject("int x; int main(){int x=2; auto f=[]{return x;}; return f();}", "was not captured");
    reject("int main(){int x=2; auto f=[]{return [=]{return x;}();}; return f();}", "was not captured");
}

void scalarConstantUses() {
    // Folding direct reads is a frontend guarantee, independent of inlining
    // or global memory analysis. The script may expose the value by address
    // in a different function in the same translation unit.
    CompileOptions options;
    options.optimization = 0;
    auto read = compile({"read.cpp", R"cpp(
        struct Packed {
            static constexpr unsigned mask = 0x1fffffu;
            static unsigned extract(unsigned x) { return (x >> 21) & mask; }
        };
        constexpr double factor = 1.5;
        constexpr bool enabled = true;
        int main() { return enabled ? int(Packed::extract(28u << 21) * factor) : 0; }
    )cpp"}, options);
    CHECK(read.module.globals.empty());
    auto take = compile({"take.cpp", R"cpp(
        struct Packed { static constexpr unsigned mask = 0x1fffffu; };
        const unsigned* address() { return &Packed::mask; }
        unsigned main() { return *address() & Packed::mask; }
    )cpp"}, options);
    CHECK(take.module.globals.size() == 1);
    CHECK(take.module.globals.front() == 0x1fffffu);
    check(R"cpp(
        constexpr int low = 5;
        constexpr int high = 7;
        const int& get(bool b) { return b ? low : high; }
        int main() {
            static constexpr int factor = 2 + 3;
            return (&get(false) == &high && &get(true) == &low) ? high * factor + high : 0;
        }
    )cpp", 42);
}

void constantValues() {
    scalarConstantUses();
    // Clang 18 preserves parameter-object identity here. GCC 13 applies
    // the copy constructor to S during deduction and rejects the call.
    check(R"cpp(
        struct Seed {
            int number;
            constexpr Seed(int n) : number(n) {}
            constexpr Seed(const Seed& other) : number(other.number + 1) {}
        };
        template<Seed S> struct Key {};
        template<Seed S> constexpr int eval(Key<S>) {
            constexpr auto next = S;
            return next.number;
        }
        constexpr Seed global{1};
        static_assert(eval(Key<global>{}) == 3);
        int main() { return eval(Key<Seed{41}>{}); }
    )cpp",
          42);
    reject(R"cpp(
        struct Piece {
            int n;
            constexpr Piece(int x) : n(x) {}
            constexpr Piece(const Piece& source) : n(n + source.n) {}
        };
        struct Group { Piece item; };
        constexpr int read() { Group source{{4}}; Group copy = source; return copy.item.n; }
        static_assert(read() == 4);
        int main() {}
    )cpp",
           "read of uninitialized variable");
    reject(R"cpp(
        struct Piece {
            int n;
            constexpr Piece(int x) : n(x) {}
        private:
            constexpr Piece(const Piece& source) : n(source.n) {}
        };
        struct Group { Piece item; };
        constexpr int read() { Group source{{4}}; Group copy = source; return copy.item.n; }
        static_assert(read() == 4);
        int main() {}
    )cpp",
           "inaccessible member function");
    reject(R"cpp(
        struct Piece {
            int n;
            const int* saved;
            constexpr Piece(int x) : n(x), saved(nullptr) {}
            constexpr Piece(const Piece& source) : n(source.n), saved(&source.n) {}
        };
        struct Group { Piece item; };
        constexpr Group make() { const Group local{{4}}; return static_cast<const Group&>(local); }
        static_assert(*make().item.saved == 4);
        int main() {}
    )cpp",
           "dangling pointer");
    reject(R"cpp(
        struct Piece {
            int n;
            constexpr Piece(int x) : n(x) {}
            constexpr Piece(const Piece& source) : n(source.n) { Piece again = source; }
        };
        constexpr int read() { Piece source{4}; Piece copy = source; return copy.n; }
        static_assert(read() == 4);
        int main() {}
    )cpp",
           "constant expression is too deep");
    reject(R"cpp(
        struct Key { int n; Key& operator=(Key) = default; };
        constexpr int read() { Key x{1}, y{2}; x = y; return x.n; }
        static_assert(read() == 2);
        int main() {}
    )cpp",
           "invalid defaulted member signature");
    reject("int main(){ int n=1; auto f=[n]{return n;}; auto g=f; g=f; }",
           "assignment to a capturing lambda");
    reject(R"cpp(
        struct Entry {
            int n;
            template<class T> Entry& operator=(T&) = delete;
        };
        constexpr int read() { Entry a{3}, b{4}; b = a; return b.n; }
        static_assert(read() == 3);
        int main() {}
    )cpp",
           "deleted assignment operator");
    reject(R"cpp(
        struct Entry {
            int n;
        private:
            template<class T> constexpr Entry& operator=(T& source) { n = source.n; return *this; }
        };
        constexpr int read() { Entry a{3}, b{4}; b = a; return b.n; }
        static_assert(read() == 3);
        int main() {}
    )cpp",
           "inaccessible member function");
    reject("struct Entry { int n; template<class T> Entry& operator=(T&)=delete; };"
           "int main(){ Entry a{3}, b{4}; b=a; }",
           "deleted function");
    reject("struct Entry { int n; private: template<class T> Entry& operator=(T&) {return *this;} };"
           "int main(){ Entry a{3}, b{4}; b=a; }",
           "inaccessible function");
    // Script arguments are evaluated in source order. A forwarding
    // constructor runs before evaluating the next argument.
    check(R"cpp(
        struct Mark {
            int n;
            constexpr Mark(int x) : n(x) {}
            template<class T> constexpr Mark(T& source) : n(++source.n) {}
        };
        constexpr int read(Mark copy, int n) { return copy.n * 10 + n; }
        constexpr int test() { Mark a{1}; return read(a, ++a.n); }
        static_assert(test() == 23);
        int main() { return test(); }
    )cpp",
          23);
    reject(R"cpp(
        struct Key {
            int n;
            constexpr Key(int i): n(i) {}
        private:
            template<class T> constexpr Key(T&) : n(9) {}
        };
        constexpr int f() { Key a{3}; Key b = a; return b.n; }
        static_assert(f() == 9);
        int main(){}
    )cpp",
           "inaccessible member function");
    reject(R"cpp(
        struct Key {
            int n;
            constexpr Key(int i) : n(i) {}
            template<class T> Key(T&) : n(7) {}
        };
        constexpr int f() { Key a{3}; Key b = a; return b.n; }
        static_assert(f() == 7);
        int main(){}
    )cpp",
           "requires a constexpr definition");
    reject(R"cpp(
        struct Key {
            int n;
            constexpr Key(int i): n(i) {}
            template<class T> constexpr Key(T& v) : n(1) { Key again = v; }
        };
        constexpr int f() { Key a{3}; Key b = a; return b.n; }
        static_assert(f());
        int main(){}
    )cpp",
           "constant expression is too deep");
    reject("struct Key { Key(int){} template<class T> Key(T&)=delete; };"
           "int main(){ Key a(3); Key b=a; }",
           "deleted function");
    reject("struct Key { Key(int){} private: template<class T> Key(T&){} };"
           "int main(){ Key a(3); Key b=a; }",
           "inaccessible function");
    reject("struct Key { Key(int){} explicit Key(const Key&)=default; };"
           "int main(){ Key a(3); Key b=a; }",
           "no matching call to 'Key::Key'");
    // GCC 13 rejects arithmetic on a reconstructed pointer in constexpr.
    // Check both the VM and evaluator retain the enclosing array bounds.
    check(R"cpp(
        struct X { int x; };
        struct Y { int y; };
        struct Z : X, Y { int k; };
        constexpr int sum() {
            Z a[] = {{{1},{2},5}, {{3},{4},7}, {{5},{6},11}};
            const Y* y = a+1;
            auto p = static_cast<const Z*>(y);
            return p[-1].k + p[1].k + int(p - a);
        }
        static_assert(sum() == 17);
        int main() { return sum(); }
    )cpp",
          17);
    // Converting constructors run before the next argument, even if the
    // source type is a plain scalar. This ordering is specific to advcc.
    check(R"cpp(
        struct Count {
            int n;
            constexpr Count(int& x) : n(++x) {}
        };
        constexpr int read(Count c, int n) { return c.n*10+n; }
        constexpr int run() { int n=3; return read(n, ++n); }
        static_assert(run()==45);
        int main() { return run(); }
    )cpp",
          45);
    // Rewriting an equality comparison swaps the parameters, not the
    // order of argument evaluation. The reference case keeps its alias.
    check(R"cpp(
        struct Score {
            int after;
            constexpr bool operator==(int x) const { return x+1 == after; }
        };
        struct Key { int n; };
        struct Copy {
            int after;
            constexpr bool operator==(Key x) const { return x.n+1 == after; }
        };
        struct Ref {
            int after;
            constexpr bool operator==(const Key& x) const { return x.n == after; }
        };
        struct Converted {
            int n;
            constexpr Converted(int* x): n(++*x) {}
        };
        constexpr bool operator==(Score s, Converted c) { return c.n+1 == s.after; }
        constexpr Score next(int& x) { return {++x}; }
        constexpr Copy copy(Key& k) { return {++k.n}; }
        constexpr Ref alias(Key& k) { return {++k.n}; }
        constexpr int run() {
            int x=5;
            Key k{2};
            int a = x == next(x);
            int b = k == copy(k);
            int c = k == alias(k);
            int d = &x == next(x);
            return 1000*a + 100*b + 10*c + d;
        }
        static_assert(run()==1111);
        int main(){return run();}
    )cpp",
          1111);
    // Both evaluators take a by-value snapshot before the next argument.
    // A reference keeps the alias and observes the later mutation instead.
    check(R"cpp(
        struct Box { int n; };
        constexpr int bump(Box& v) { return ++v.n; }
        constexpr int value(Box v, int later) { return v.n * 10 + later; }
        constexpr int alias(const Box& v, int later) { return v.n * 10 + later; }
        constexpr int run() {
            Box v{3};
            int first = value(v, bump(v));
            int second = alias(v, bump(v));
            return first * 100 + second;
        }
        constexpr int answer = run();
        static_assert(answer == 3455);
        int main() { return answer == run() ? answer : -1; }
    )cpp",
          3455);
    reject(R"cpp(
        struct A {
            int x;
            constexpr A(int n):x(n){}
            A(const A& v):x(v.x+1){}
        };
        struct Outer { A member; };
        constexpr Outer seed{A{2}};
        constexpr auto bad = seed;
        int main(){}
    )cpp",
           "requires a constexpr definition");
    reject(R"cpp(
        struct A { int n; constexpr A(int v):n(v){} A(const A&)=delete; };
        constexpr int use(A a){return a.n;}
        constexpr A value{2};
        constexpr int bad=use(value);
        int main(){}
    )cpp",
           "unsupported constexpr copy");
    reject(R"cpp(
        struct A { int x; A& operator=(const A& v){ x=v.x+1; return *this; } };
        constexpr int run(){A a{1}, b{2}; a=b; return a.x;}
        constexpr int bad=run();
        int main(){}
    )cpp",
           "requires a constexpr definition");
    reject(R"cpp(
        struct A { const int x; };
        constexpr int run(){A a{1}, b{2}; a=b; return a.x;}
        constexpr int bad=run();
        int main(){}
    )cpp",
           "const object");
    reject(R"cpp(
        struct A { int x; };
        constexpr A seed{3};
        constexpr int run(){const auto& a=seed; return ++a.x;}
        constexpr int bad=run();
        int main(){}
    )cpp",
           "modification of const variable");
    reject(R"cpp(
        struct A { int x; };
        A seed{3};
        constexpr A bad = seed;
        int main(){}
    )cpp",
           "non-constant global");
}

void constantConversions() {
    // A compound assignment evaluates the right operand first, regardless
    // of whether the selected operator is a member or a free function.
    // GCC 13 gives different answers at -O0 and -O2 for this case.
    check(R"cpp(
        struct Points {
            int n;
            constexpr void operator+=(double x) { n += int(2 * x); }
        };
        constexpr void operator+=(Points& p, int x) { p.n += x; }
        constexpr Points& left(int& log, Points& p) { log = log * 10 + 2; return p; }
        constexpr int right(int& log) { log = log * 10 + 1; return 3; }
        constexpr int run() {
            int log = 0;
            Points p{0};
            left(log, p) += right(log);
            left(log, p) += double(right(log));
            return log * 10 + p.n;
        }
        static_assert(run() == 12129);
        int main() {return run();}
    )cpp",
          12129);
    // Conversion is part of evaluating the argument. It can mutate the
    // object before the following argument, for constructors as for calls.
    check(R"cpp(
        struct Count {
            int n;
            constexpr operator int() { return ++n; }
        };
        struct Pair {
            int n;
            constexpr Pair(int a, int b) : n(10 * a + b) {}
        };
        constexpr int take(int a, int b) { return 10 * a + b; }
        constexpr int run() {
            Count c{1};
            int first = take(c, ++c.n);
            Pair pair(c, ++c.n);
            return first * 100 + pair.n;
        }
        constexpr int answer = run();
        static_assert(answer == 2345);
        int main(){return run();}
    )cpp",
          2345);
    check(R"cpp(
        struct Box { int n; constexpr operator int&(){ return n; } };
        constexpr int read(int& n){return n;}
        constexpr int n = read(Box{4});
        int main(){return n;}
    )cpp",
          4);
    reject("struct A{operator int() const{return 1;}}; constexpr int n=A{}; int main(){}",
           "requires a constexpr definition");
    reject("struct A{constexpr explicit operator bool() const{return true;}}; constexpr bool b=A{}; int "
           "main(){}",
           "no matching conversion");
    reject("struct A{constexpr operator int() const=delete;}; constexpr int n=A{}; int main(){}",
           "use of deleted function");
    reject("class A{constexpr operator int() const{return 2;}}; constexpr int n=A{}; int main(){}",
           "inaccessible member function");
    reject(R"cpp(
        struct A {
            constexpr operator int() const{return 2;}
            constexpr operator double() const{return 1.;}
        };
        constexpr int n=A{}+1;
        int main(){}
    )cpp",
           "ambiguous conversion");
    reject(R"cpp(
        struct A {int n; constexpr operator int(){return ++n;}};
        constexpr A a{3};
        constexpr int n=a;
        int main(){}
    )cpp",
           "no matching conversion");
    reject(R"cpp(
        struct A {constexpr operator int&() const{int value=4;return value;}};
        constexpr int n=A{};
        int main(){}
    )cpp",
           "dangling constexpr reference");
    reject(R"cpp(
        struct A {int n; constexpr operator int&(){return n;}};
        constexpr int run(){int& x=A{2}; return x;}
        constexpr int n=run();
        int main(){}
    )cpp",
           "dangling constexpr reference");
    reject(R"cpp(
        struct A {virtual int f()const{return 1;}};
        constexpr A a{};
        int main(){}
    )cpp",
           "unsupported constexpr class");
}

void constantInheritance() {
    reject("struct A{static int f(const A* p,int n=4){return n;}int f(int n)const{return n+1;}};"
           "int main(){return A{}.f();}",
           "no matching call");
    reject("struct A{static int f(int);int f(const int) const;}; int main(){}",
           "static and non-static members require different parameters");
    reject("struct A{int f();static int f();}; int main(){}",
           "static and non-static members require different parameters");
    reject("struct A{int f(){return 1;}};int main(){A a{};return A::f(&a);}",
           "non-static member function requires an object");
    reject("struct A{int f(int){return 1;}static int f(double){return 2;}};int main(){return A::f(3);}",
           "non-static member function requires an object");
    reject("struct A{constexpr int f(int)const{return 1;}static constexpr int f(double){return 2;}};"
           "constexpr int n=A::f(3);int main(){return n;}",
           "non-static member function requires an object");
    reject("struct A{int f(){return 1;}static int f(A* x=nullptr){return 2;}};"
           "int main(){return A::f();}",
           "ambiguous call");
    reject("struct R{static int f(int);int f(double);};int main(){auto p=R{}.f;}",
           "ambiguous function address");
    reject("struct R{static int f(int);int f(double);};int main(){auto p=&R::f;}",
           "ambiguous member function address");
    // A substitution can discard an invalid address, but not an error in
    // the body instantiated to deduce the addressed function's result.
    reject(R"cpp(
        template<class T> struct Probe { static auto read() { return T::missing; } };
        template<class T> auto score(int) -> decltype(&T::read, 0) { return 2; }
        template<class T> int score(double) { return 1; }
        struct Empty {};
        int main() { return score<Probe<Empty>>(0); }
    )cpp",
           "expected an object");
    reject("struct R{static constexpr int f(int x){return x;}int f(double);};"
           "constexpr auto fn=R{}.f;int main(){}",
           "ambiguous function address");
    reject("struct R{template<class T=int>static int f(T){return 0;}};int main(){auto p=R{}.f;}",
           "template address requires a target");
    reject("struct R{static int f(int);template<class T>static int f(T){return 0;}};"
           "int main(){auto p=&R{}.f;}",
           "template address requires a target");
    reject("struct R{int f(int x){return x;}};int main(){return R{}.f<>(1);}", "expected a member template");
    reject("struct R{int n;};int main(){return R{}.n<>;}", "expected a member template");
    reject("int main(){auto f=[](int x){return x;};return f.operator()<>(1);}", "expected a template lambda");
    reject(R"cpp(
        struct A { static constexpr int n = 5; };
        struct B { static constexpr int n(int x){return x+1;} };
        struct C : A, B {};
        constexpr auto ambiguous = C{}.n;
        int main(){}
    )cpp",
           "ambiguous base class");
    reject(R"cpp(
        struct A { int n; };
        struct B { static int n(int x){return x+1;} };
        struct C : A, B {};
        int main(){return C{}.n(3);}
    )cpp",
           "ambiguous base class");
    // GCC accepts an overload selected by the target pointer through
    // an object expression. Clang 18 rejects that spelling.
    check(R"cpp(
        using Rule = int (*)(int);
        struct Spell {
            static constexpr int cost(int x) { return 3*x; }
            static constexpr int cost(double x) { return static_cast<int>(x)+4; }
        };
        struct Special : Spell {};
        constexpr Rule choose() { return Special{}.cost; }
        constexpr int run() {
            Spell spell{};
            auto p = &spell;
            int (*a)(double) = &p->cost;
            Rule b = nullptr;
            b = spell.cost;
            return a(2.0) + b(3) + choose()(4);
        }
        static_assert(run() == 27);
        int main() { return run(); }
    )cpp",
          27);
    reject("struct A{static int f(int);static int f(double);};int main(){auto p=A{}.f;}",
           "ambiguous function address");
    reject("struct A{int f(int);};int main(){auto p=&A{}.f;}", "no matching function address");
    reject("class A{static constexpr int f(){return 1;}};constexpr auto p=A{}.f;int main(){}",
           "inaccessible static function");
    reject("struct A{static int f();};struct B:private A{};int main(){auto p=B{}.f;}",
           "inaccessible base class");
    reject("struct A{static constexpr int f(){return 1;}}; struct B{static constexpr int f(){return 2;}};"
           "struct C:A,B{};constexpr auto p=C{}.f;int main(){}",
           "ambiguous base class");
    reject(R"cpp(
        class Limits { static constexpr int hidden = 7; };
        constexpr int bad = Limits{}.hidden;
        int main(){}
    )cpp",
           "inaccessible static data member");
    reject(R"cpp(
        struct Limits { inline static int count = 3; };
        constexpr int bad = Limits{}.count;
        int main(){}
    )cpp",
           "non-constant global");
    reject(R"cpp(
        struct Left { static constexpr int n = 1; };
        struct Right { static constexpr int n = 2; };
        struct Both : Left, Right {};
        constexpr int bad = Both{}.n;
        int main(){}
    )cpp",
           "ambiguous base class");
    reject(R"cpp(
        struct Limits { static constexpr int n = 1; };
        struct Private : private Limits {};
        constexpr int bad = Private{}.n;
        int main(){}
    )cpp",
           "inaccessible base class");
    reject(R"cpp(
        struct Limits { static constexpr int n = 1; };
        Limits get() { return {}; }
        constexpr int bad = get().n;
        int main(){}
    )cpp",
           "requires a constexpr definition");
    reject(R"cpp(
        struct A {int n=2;};
        struct B : private A {};
        struct D : B {constexpr int read() const { return n; }};
        constexpr int bad = D{}.read();
        int main(){}
    )cpp",
           "inaccessible base class");
    reject(R"cpp(
        struct A { int n; };
        struct B { int n; };
        struct C : A, B {};
        constexpr int bad = C{{3}, {8}}.n;
        int main(){}
    )cpp",
           "ambiguous base class");
    reject(R"cpp(
        struct A { constexpr int get(int) const {return 1;} };
        struct B { constexpr int get(bool) const {return 2;} };
        struct C : A, B {};
        constexpr int bad = C{}.get(3);
        int main(){}
    )cpp",
           "ambiguous base class");
    reject(R"cpp(
        struct A { constexpr int get() const {return 1;} };
        class B : public A { using A::get; };
        constexpr int bad = B{}.get();
        int main(){}
    )cpp",
           "inaccessible member function");
    reject(R"cpp(
        struct A { int n = 3; };
        class B : private A {};
        constexpr int read(const A& a){return a.n;}
        constexpr int bad = read(B{});
        int main(){}
    )cpp",
           "inaccessible base class");
    reject(R"cpp(
        struct A { constexpr int get(int) const {return 1;} };
        struct B { int get(bool) const {return 2;} };
        struct C : A, B { using A::get, B::get; };
        constexpr int bad = C{}.get(true);
        int main(){}
    )cpp",
           "requires a constexpr definition");
    reject(R"cpp(
        struct A { int n; };
        struct B { int n; constexpr int& get(){return n;} };
        struct C : A, B { using B::get; };
        constexpr int read(){int& p=C{{1},{2}}.get(); return p;}
        constexpr int bad=read();
        int main(){}
    )cpp",
           "dangling constexpr reference");
    reject(R"cpp(
        struct A { int n; constexpr A(int x):n(x){} };
        struct B : A {};
        constexpr A bad = B{{1}};
        int main(){}
    )cpp",
           "unsupported constexpr slice");
    reject(R"cpp(
        struct A { int n; template<class T> constexpr A& operator=(const T&){n=6;return *this;} };
        struct B : A {};
        constexpr int read(){A a{1}; a=B{{3}}; return a.n;}
        constexpr int bad=read();
        int main(){}
    )cpp",
           "unsupported constexpr slice");
    reject(R"cpp(
        template<class F> struct Policy : F {using F::operator();};
        template<class F> Policy(F) -> Policy<F>;
        constexpr int run(){
            auto p=Policy{[n=2](int hp){return n+hp;}};
            auto [hidden]=p;
            return hidden;
        }
        constexpr int bad=run();
        int main(){}
    )cpp",
           "cannot decompose a lambda closure");
}

void constantOperators() {
    // Check lifetime against the owner of an alias, not when its storage
    // was allocated. A prvalue may become a by-value parameter in place.
    reject(R"cpp(
        struct Box { int n; };
        constexpr int& borrow(Box value) { return value.n; }
        constexpr int n = borrow(Box{7});
        int main(){}
    )cpp",
           "dangling constexpr reference return");
    reject(R"cpp(
        struct Box { int n; };
        constexpr int& borrow(Box value, Box& other) { return value.n; }
        constexpr int run() { Box value{3}; return borrow(value, value); }
        constexpr int n = run();
        int main(){}
    )cpp",
           "dangling constexpr reference return");
    reject(R"cpp(
        struct Table {
            constexpr int& operator[](int i) { int local = i; return local; }
        };
        constexpr int n = Table{}[4];
        int main(){}
    )cpp",
           "dangling constexpr reference return");
    reject(R"cpp(
        constexpr const int& pass(const int& value) { return value; }
        constexpr const int& leak() { return pass(2); }
        constexpr int value = leak();
        int main(){}
    )cpp",
           "dangling constexpr reference return");
    reject(R"cpp(
        struct Box { int n; };
        constexpr const Box& pass(const Box& value) { return value; }
        constexpr int run() { const int& alias = pass(Box{3}).n; return alias; }
        constexpr int n = run();
        int main(){}
    )cpp",
           "dangling constexpr reference to a temporary");
    reject(R"cpp(
        struct Box { int n; constexpr int& operator()() { return n; } };
        constexpr int run() { int& alias = Box{3}(); return alias; }
        constexpr int n = run();
        int main(){}
    )cpp",
           "dangling constexpr reference to a temporary");
    reject(R"cpp(
        constexpr int table[2] = {1, 2};
        constexpr int& first() { return table[0]; }
        constexpr int n = first();
        int main(){}
    )cpp",
           "invalid constexpr reference return");
    reject(R"cpp(
        struct Box { int n; constexpr const int& operator()() const { return n; } };
        constexpr int run() { Box b{1}; b() = 3; return b.n; }
        constexpr int n = run();
        int main(){}
    )cpp",
           "modification of const variable");
    reject(R"cpp(
        struct Box { int n; int operator[](int i) const { return n+i; } };
        constexpr int n = Box{4}[0];
        int main(){}
    )cpp",
           "requires a constexpr definition");
    check(R"cpp(
        struct Box { int n; constexpr int* operator()() { return &n; } };
        constexpr int n = *Box{3}();
        int main(){return n;}
    )cpp",
          3);
}

void constantPointers() {
    // A specialization addressed before its body is parsed retains its
    // identity. Clang 18 rejects the constant call even after the definition.
    check(R"cpp(
        template<class T> constexpr T add(T, T step=T(1));
        constexpr auto raise = &add<int>;
        template<class U> constexpr U add(U x, U delta) { return x + delta; }
        static_assert(raise(5, 4)==9);
        static_assert(raise==&add<int>);
        int main(){return add(8)+raise(2,1);}
    )cpp",
          12);

    // Full-expression temporaries can be used by a nested call but cannot
    // supply the target of a later dereference. Alias checks follow the
    // pointee, including when a pointer was passed to a reference helper.
    reject(R"cpp(
        struct Box { int n; constexpr int* data() { return &n; } };
        constexpr int run() { auto p = Box{2}.data(); return *p; }
        constexpr int result = run();
        int main(){}
    )cpp",
           "dangling pointer");
    reject(R"cpp(
        struct Box { int n; constexpr int* data() { return &n; } };
        constexpr int& get(int* p) { return *p; }
        constexpr int run() { int& x = get(Box{2}.data()); return x; }
        constexpr int result = run();
        int main(){}
    )cpp",
           "dangling constexpr reference");
    reject(R"cpp(
        constexpr void leak(int*& p) { int value = 3; p = &value; }
        constexpr int run() { int* p = nullptr; leak(p); return *p; }
        constexpr int result = run();
        int main(){}
    )cpp",
           "dangling pointer");
    reject(R"cpp(
        constexpr int run() {
            int* p = nullptr;
            { int cells[2] = {4,5}; p = cells + 1; }
            return *p;
        }
        constexpr int result = run();
        int main(){}
    )cpp",
           "dangling pointer");
    reject(R"cpp(
        struct Cost { int n; };
        constexpr int* leak(Cost c) { return &c.n; }
        constexpr int result = *leak(Cost{4});
        int main(){}
    )cpp",
           "dangling constexpr pointer return");
    reject(R"cpp(
        constexpr int* local() { int a[] = {4,5}; return a; }
        constexpr int result = *local();
        int main(){}
    )cpp",
           "dangling constexpr pointer return");
    auto invalid = [](std::string body, std::string_view message) {
        reject("constexpr int run() { int a[] = {2, 3}; " + body + " } constexpr int n = run(); int main(){}",
               message);
    };
    invalid("int* p = nullptr; return *p;", "null pointer");
    invalid("int* slots[2]{}; return *slots[1];", "null pointer");
    invalid("int* p = a; int** pp = &p; return **(pp + 1);", "past-the-end");
    invalid("int* p = a; int** pp = &p; {int b=7; *pp=&b;} return **pp;", "dangling pointer");
    invalid("int** pp{}; {int* q=a; pp=&q;} return **pp;", "dangling pointer");
    invalid("int* slots[1]{}; {int b=7; *slots=&b;} return *slots[0];", "dangling pointer");
    invalid("int* const slots[] = {a}; *slots=a+1; return 0;", "modification of const variable");
    invalid("int* p=a;const int** q=&p;return **q;", "invalid constexpr pointer conversion");
    check("constexpr int a=5;constexpr const int* table[]={&a};static_assert(*table[0]==5);"
          "int main(){return *table[0];}",
          5);
    invalid("return *(a + 2);", "past-the-end");
    invalid("return *(a + 3);", "pointer arithmetic out of bounds");
    invalid("return *(a - 1);", "pointer arithmetic out of bounds");
    invalid("return *(a + 18446744073709551615u);", "pointer arithmetic out of bounds");
    invalid("return *(a - (-9223372036854775807 - 1));", "pointer arithmetic out of bounds");
    invalid("int b[] = {3,4}; return a - b;", "same array");
    invalid("int b[] = {3,4}; return a < b;", "same array");
    invalid("const int* p = a; *p = 7; return *p;", "modification of const variable");
    invalid("return int(a + 1);", "invalid constant conversion");
    invalid("return *static_cast<int*>(123);", "invalid constant conversion");
    reject("constexpr int data[]={1,2};constexpr const int* p=data;static_assert(p[2]);int main(){}",
           "past-the-end");
    reject("constexpr int data[]={1,2};constexpr auto p=&data[0];constexpr auto q=p-1;int main(){}",
           "pointer arithmetic out of bounds");
    reject("int a[]={1,2};constexpr auto p=a+1;static_assert(*p==2);int main(){}",
           "read of non-constant global");
    reject("int a[3],b[3];constexpr auto p=a+1;constexpr auto n=p-b;int main(){}", "same array");
    reject("struct S{int x[2],y[2];};S s;constexpr auto p=s.x;constexpr auto n=p-s.y;int main(){}",
           "same array");
    reject("int n;constexpr auto ptr=&n;constexpr int f(){return ++*ptr;}constexpr int x=f();int main(){}",
           "may only modify local variables");
    reject("int main(){constexpr int n=3;constexpr auto p=&n;return *p;}",
           "pointer cannot escape constant evaluation");
    reject(R"cpp(
        struct Pair { int a, b; };
        constexpr int run() { Pair x{1,2}; int* p = &x.a; return p[1]; }
        constexpr int result = run();
        int main(){}
    )cpp",
           "past-the-end");
}

void covariantDiagnostics() {
    auto invalid = [](std::string slot, std::string result, std::string extra = {},
                      std::string_view message = "incompatible override return type") {
        reject("struct B{};struct D:B{};" + extra + "struct V{virtual " + slot + " f()=0;};" +
                   "struct Impl:V{" + result + " f() override=0;};int main(){}",
               message);
    };
    invalid("int", "double");
    invalid("int*", "unsigned*");
    invalid("B*", "Other*", "struct Other{};");
    invalid("B**", "D**");
    invalid("B*", "const D*");
    invalid("B*", "D&");
    invalid("B&", "D&&");
    invalid("B&&", "D&");
    invalid("B*", "Incomplete*", "struct Incomplete;");
    invalid("B*", "Hidden*", "struct Hidden:private B{};", "inaccessible base in covariant return type");
    invalid("B*", "Shared*", "struct L:B{};struct R:B{};struct Shared:L,R{};",
            "ambiguous base in covariant return type");
}

void staticInitialization() {
    reject("int main(){constinit int i=3;}", "requires static storage");
    reject("struct S{constinit int i;};int main(){}", "requires static storage");
    reject("constexpr constinit int i=1;int main(){}", "cannot be constexpr");
    reject("struct S{static constinit int i;};int S::i=4;int main(){}", "requires constinit");
    reject("extern int i;extern constinit int i;int i=4;int main(){}", "requires constinit");
    reject("int f(){return 1;}constinit int a[]={1,f()};int main(){}", "requires a constexpr definition");
    reject("struct S{int n;S(int i):n(i){}};constinit S s(2);int main(){}",
           "requires a constexpr definition");
    reject("struct S{int n;int x=5;};constinit S s;int main(){}", "uninitialized element");
    reject("int f(int n){static constinit auto x=n;return x;}int main(){return f(1);}", "non-constant local");
    reject("int n;constinit int x=n;int main(){}", "non-constant global");
    reject("constinit int n=3;static_assert(n==3);int main(){}", "non-constant global");
    reject("constinit const int n;int main(){}", "requires an initializer");
    reject("constinit int& ref=1;int main(){}", "matching lvalue");
    reject("constexpr int& a=1;int main(){}", "matching lvalue");
    reject("constexpr int n=1;constexpr int& a=n;int main(){}", "matching lvalue");
    reject("int n=4;constexpr auto& a=n;static_assert(a==4);int main(){}", "non-constant global");
    reject("constexpr int&& a=2;static_assert(a==2);int main(){}", "non-constant global");
    reject("constexpr int a[]={1,2};constexpr auto& b=a;int main(){b[1]=3;}", "modifiable lvalue");
    reject("constexpr const int& get(const int& x){return x;}constexpr const int& a=get(3);int main(){}",
           "non-null pointer cannot escape");
    reject("constexpr const int& get(){int n=1;return n;}constexpr auto& a=get();int main(){}",
           "dangling constexpr reference return");
    reject("using F=int(int);constexpr F& a=*(F*)nullptr;int main(){}", "null function pointer");
}

void constantMove() {
    reject(R"cpp(
        constexpr int&& leak() { int value = 3; return static_cast<int&&>(value); }
        constexpr int result = leak();
        int main(){}
    )cpp",
           "dangling constexpr reference return");
    reject(R"cpp(
        constexpr int&& leak(int value) { return static_cast<int&&>(value); }
        constexpr int result = leak(3);
        int main(){}
    )cpp",
           "dangling constexpr reference return");
    reject(R"cpp(
        constexpr int&& pass(int&& value) { return static_cast<int&&>(value); }
        constexpr int run(){ int&& alias = pass(3); return alias; }
        constexpr int result = run();
        int main(){}
    )cpp",
           "dangling constexpr reference to a temporary");
    reject(R"cpp(
        constexpr int run() { int x = 3; int&& alias = x; return alias; }
        constexpr int result = run();
        int main(){}
    )cpp",
           "cannot bind rvalue reference to lvalue");
    reject(R"cpp(
        constexpr int run() { const int value = 3; return static_cast<int&&>(value); }
        constexpr int result = run();
        int main(){}
    )cpp",
           "unsupported constexpr reference cast");
    reject(R"cpp(
        struct Item {
            int n;
            constexpr Item(int n):n(n){}
            Item(Item&& other):n(other.n + 1){}
        };
        struct Pair { Item first, second; };
        constexpr int run() {
            Pair source{Item{3}, Item{5}};
            Pair target = static_cast<Pair&&>(source);
            return target.first.n;
        }
        constexpr int result = run();
        int main(){}
    )cpp",
           "requires a constexpr definition");
    reject(R"cpp(
        struct Item {
            int n;
            constexpr Item(int n):n(n){}
            Item(const Item&) = default;
            Item(Item&&) = delete;
        };
        constexpr int run() {
            Item original{3};
            Item copy = static_cast<Item&&>(original);
            return copy.n;
        }
        constexpr int result = run();
        int main(){}
    )cpp",
           "unsupported constexpr move operation");
    reject(R"cpp(
        struct Item {
            int n;
            constexpr Item(int n):n(n){}
            Item(Item&&) = default;
        };
        constexpr int run() {
            const Item original{3};
            Item copy = static_cast<const Item&&>(original);
            return copy.n;
        }
        constexpr int result = run();
        int main(){}
    )cpp",
           "unsupported constexpr copy of a move-only object");
    reject(R"cpp(
        struct Leaf {
            int n;
            constexpr Leaf(int x) : n(x) {}
            template<class R, class = typename R::unknown>
            constexpr Leaf(R&) : n(42) {}
            Leaf(const Leaf&) = delete;
        };
        constexpr int read() { Leaf x{1}; Leaf copy = x; return copy.n; }
        constexpr int bad = read();
        int main(){}
    )cpp",
           "unsupported constexpr copy operation");
    reject(R"cpp(
        struct Item {
            int n;
            Item& operator=(Item&& other) { n = other.n + 1; return *this; }
        };
        constexpr int run() {
            Item source{3}, target{4};
            target = static_cast<Item&&>(source);
            return target.n;
        }
        constexpr int result = run();
        int main(){}
    )cpp",
           "requires a constexpr definition");
}

void constantLambdas() {
    reject(R"cpp(
        constexpr int run() {
            auto get = [](bool yes) { if (yes) return 2; };
            get(false);
            return 0;
        }
        constexpr int result = run();
        int main() {}
    )cpp",
           "missing return value in constexpr call");
    // The dialect initializes captures in source order. Native C++ does
    // not specify their relative order, so test this contract separately.
    check(R"cpp(
        constexpr int run() {
            int i = 1;
            auto score = [first = ++i, second = ++i] { return first * 10 + second; };
            return score();
        }
        static_assert(run() == 23);
        int main() { return run(); }
    )cpp",
          23);
    reject(R"cpp(
        constexpr int seed = 5;
        constexpr int run(int seed) { return [] { return seed; }(); }
        constexpr int result = run(3);
        int main() {}
    )cpp",
           "was not captured");
    reject(R"cpp(
        int host(int x) { return x; }
        constexpr int result = [](int x) { return host(x); }(4);
        int main() {}
    )cpp",
           "requires a constexpr definition");
    reject(R"cpp(
        constexpr auto next = [n = 1]() mutable { return ++n; };
        constexpr int result = next();
        int main() {}
    )cpp",
           "mutable lambda requires a non-const closure");
    reject(R"cpp(
        constexpr auto get = [&value = 1] { return value; };
        int main() {}
    )cpp",
           "reference capture requires an lvalue");
    reject(R"cpp(
        constexpr auto get = [value = 3] { return value; };
        constexpr int result = get.value;
        int main() {}
    )cpp",
           "cannot access a lambda capture as a member");
    reject(R"cpp(
        constexpr auto make(int n) { return [&n] { return n; }; }
        constexpr int result = make(8)();
        int main() {}
    )cpp",
           "dangling pointer");
    reject(R"cpp(
        constexpr auto make(int n) {
            auto inner = [&] { return n; };
            return [inner] { return inner(); };
        }
        constexpr auto saved = make(5);
        int main() {}
    )cpp",
           "reference capture cannot escape");
    reject(R"cpp(
        constexpr int run() {
            const int& alias = [n = 5]() -> const int& { return n; }();
            return alias;
        }
        constexpr int result = run();
        int main() {}
    )cpp",
           "dangling constexpr reference to a temporary");
    reject(R"cpp(
        constexpr auto run() {
            int x = 2;
            return [p = &x] { return *p; };
        }
        constexpr auto result = run();
        int main() {}
    )cpp",
           "pointer cannot escape constant evaluation");
}

void constantCaptures() {
    reject(R"cpp(
        struct Gauge { int n; constexpr int read(){return []{return this->n;}();} };
        constexpr int bad=Gauge{1}.read();
        int main(){}
    )cpp",
           "this was not captured");
    reject(R"cpp(
        struct Gauge { int n; constexpr int read(){return [*this]{return ++n;}();} };
        constexpr int bad=Gauge{1}.read();
        int main(){}
    )cpp",
           "modification of const variable");
    reject(R"cpp(
        struct Gauge {
            int n;
            constexpr Gauge(int x):n(x){}
            Gauge(const Gauge& other):n(other.n+1){}
            constexpr int read(){return [*this]{return n;}();}
        };
        constexpr int bad=Gauge{1}.read();
        int main(){}
    )cpp",
           "requires a constexpr definition");
    reject(R"cpp(
        struct Gauge {
            int n;
            constexpr Gauge(int x):n(x){}
            template<class T> Gauge(T&) = delete;
        };
        constexpr int run(){Gauge g{2};auto f=[g]{return g.n;};return f();}
        constexpr int bad=run();
        int main(){}
    )cpp",
           "unsupported constexpr copy operation");
    reject(R"cpp(
        struct Gauge { int n; constexpr auto reader() const{return [this]{return n;};} };
        constexpr auto bad=Gauge{2}.reader();
        int main(){}
    )cpp",
           "pointer cannot escape constant evaluation");
    reject(R"cpp(
        struct Gauge { int n; constexpr auto reader(){return [this]{return n;};} };
        constexpr auto get(){Gauge gauge{2};return gauge.reader();}
        constexpr int bad=get()();
        int main(){}
    )cpp",
           "dangling pointer");
    reject(R"cpp(
        struct Gauge { int n; constexpr auto reader(){return [this]{return n;};} };
        constexpr int run(){auto get=Gauge{2}.reader();return get();}
        constexpr int bad=run();
        int main(){}
    )cpp",
           "dangling pointer");
    reject(R"cpp(
        constexpr auto leak(int& n){int* p=&n;return [&p]{return *p;};}
        constexpr int run(){int n=3;auto read=leak(n);return read();}
        constexpr int bad=run();
        int main(){}
    )cpp",
           "dangling pointer");
    reject(R"cpp(
        struct View { const int* p; };
        constexpr int values[]{1,2};
        constexpr View v{values};
        constexpr int run(){auto copy=v;*const_cast<int*>(copy.p)=3;return *copy.p;}
        static_assert(run()==3);
        int main(){}
    )cpp",
           "modification of const variable");
    reject(R"cpp(
        struct View { int* p; };
        struct Record { View view; };
        constexpr Record leak(){int n=3;Record r{{nullptr}};r.view.p=&n;auto copy=r;return copy;}
        constexpr Record bad=leak();
        int main(){}
    )cpp",
           "pointer cannot escape constant evaluation");
    reject(R"cpp(
        struct View { int* p; };
        constexpr View leak(){int n=3;return {&n};}
        constexpr int bad=*leak().p;
        int main(){}
    )cpp",
           "dangling pointer");
    reject(R"cpp(
        struct View { int* p; };
        constexpr int run(){int n=3;const View v{&n};v.p=nullptr;return n;}
        constexpr int bad=run();
        int main(){}
    )cpp",
           "modification of const variable");
    reject(R"cpp(
        struct Base {int n=7;};
        struct Hidden : private Base {};
        struct Derived : Hidden {constexpr Base* leak(){return this;}};
        constexpr int bad=Derived{}.leak()->n;
        int main(){}
    )cpp",
           "inaccessible base class");
    reject(R"cpp(
        struct A {int a;};
        struct B {int b;};
        struct C : A,B {};
        constexpr int run(){C c[]{{{1},{2}},{{3},{4}}};B* p=c;return p[1].b;}
        constexpr int bad=run();
        int main(){}
    )cpp",
           "past-the-end");
    // A named return copies the pointer, even when it points into the
    // original object. Only complete prvalues donate their identity.
    reject(R"cpp(
        struct State {int n;int* p;constexpr State(int x):n(x),p(&n){}};
        constexpr State make(){State s{3};return s;}
        constexpr int bad=*make().p;
        int main(){}
    )cpp",
           "dangling pointer");
}

void constantBindings() {
    reject(R"cpp(
        struct Cycle {
            constexpr Cycle() : Cycle(1) {}
            constexpr Cycle(int) : Cycle() {}
        };
        constexpr Cycle value{};
        int main() {}
    )cpp",
           "recursive constexpr constructor delegation");
    reject(R"cpp(
        constexpr int run() { int a[]{1, 2}; auto [x] = a; return x; }
        constexpr int result = run();
        int main() {}
    )cpp",
           "array binding count mismatch");
    reject(R"cpp(
        constexpr int run() { int a[]{1, 2}; auto [x, x] = a; return x; }
        constexpr int result = run();
        int main() {}
    )cpp",
           "duplicate structured binding name");
    reject(R"cpp(
        constexpr int run() { const int a[]{1, 2}; auto [x, y] = a; return ++x; }
        constexpr int result = run();
        int main() {}
    )cpp",
           "modification of const variable");
    reject(R"cpp(
        struct S { int x; };
        constexpr int run() { auto& [value] = S{2}; return value; }
        constexpr int result = run();
        int main() {}
    )cpp",
           "cannot bind non-const reference to temporary");
    reject(R"cpp(
        struct S { int x; };
        constexpr int& extract(S& item) { auto [value] = item; return value; }
        constexpr int run() { S item{4}; return extract(item); }
        constexpr int result = run();
        int main() {}
    )cpp",
           "dangling constexpr reference return");
    reject(R"cpp(
        struct S { int x; };
        constexpr int run() {
            S items[1] = {{2}};
            int* saved = nullptr;
            for (auto [value] : items) saved = &value;
            return *saved;
        }
        constexpr int result = run();
        int main() {}
    )cpp",
           "dangling pointer");
    reject(R"cpp(
        struct A { int x; };
        struct B { int y; };
        struct Both : A, B {};
        constexpr int run() { Both pair{}; auto [x, y] = pair; return x + y; }
        constexpr int result = run();
        int main() {}
    )cpp",
           "members must come from one subobject");
    reject(R"cpp(
        class Entry {
            int hidden;
        public:
            constexpr Entry(int value) : hidden(value) {}
        };
        constexpr int run() { Entry item(3); auto& [x] = item; return x; }
        constexpr int result = run();
        int main() {}
    )cpp",
           "inaccessible data member");
    reject(R"cpp(
        struct Entry {
            int x;
            constexpr Entry(int n) : x(n) {}
            Entry(const Entry& source) : x(source.x + 1) {}
        };
        constexpr int run() { Entry item(3); auto [x] = item; return x; }
        constexpr int result = run();
        int main() {}
    )cpp",
           "requires a constexpr definition");
}

void reentrantStatic(unsigned level) {
    CompileOptions options;
    options.optimization = level;
    auto compilation = compile({"guard.cpp", R"cpp(
        int once(int x) { static int y = x ? once(x-1) : 10; return ++y; }
        int main(){ return once(1); }
    )cpp"},
                               options);
    vm::Machine machine(buildImage(compilation, level != 0).program);
    for (int i = 0; i < 2; ++i) {
        auto r = machine.execute();
        CHECK(r.fault == vm::Fault::trap && r.trapCode == 1);
    }
}

void stateful(unsigned level) {
    const auto src = R"cpp(
        #include <mock>
        int counter = step(4);
        int active;
        void init() { counter = step(counter); active = 1; }
        int pair(int a, int b) { return 10 * a + b; }
        int decide(int x) {
            int v = pair(step(x), step(x));
            return counter++ + active * v;
        }
    )cpp";
    CompileOptions options;
    options.optimization = level;
    options.include = [](auto file, auto from, bool angled) -> std::optional<Source> {
        CHECK(angled && file == "mock" && from == "decisions.cpp");
        return Source{"mock", "int step(int x){return __builtin_sys(0,&x,1);}"};
    };
    auto image = buildImage(compile({"decisions.cpp", src}, options), level != 0);
    CHECK(image.initializer != ir::none);
    CHECK(image.arguments == std::vector<Type>{Type::i64} && image.result == Type::i64);
    for (int i = 0; i < 2; ++i) {
        Word count = 0;
        vm::SystemCall step = probes::handler(1, 3, [&](auto args, auto result) {
            result[0] = args[0] + ++count;
            return true;
        });
        vm::Machine vm(image.program, {}, {step});
        CHECK(vm.invoke(image.initializer, 100));
        CHECK(count == 2);
        vm.entryFrame()[1] = 3;
        CHECK(vm.execute() && vm.entryFrame()[0] == 7 + 67);
        vm.entryFrame()[1] = 1;
        CHECK(vm.execute() && vm.entryFrame()[0] == 8 + 67);
        CHECK(count == 6);
    }
}
} // namespace

int main() {
    reject("unsigned __builtin_sys(unsigned,void*,unsigned){return 0;} int main(){}", "__builtin_sys");
    reject("int __builtin_sys(int); int main(){}", "__builtin_sys");
    reject("auto p=&__builtin_sys; int main(){}", "cannot take address");
    for (unsigned level : {0u, 1u, 2u}) {
        CompileOptions options;
        options.optimization = level;
        auto compilation = compile({"sys.cpp", R"cpp(
            unsigned __builtin_sys(unsigned, void*, unsigned);
            unsigned main(unsigned id) {
                unsigned data[2] = {7, 8};
                __builtin_sys(id, data, 2);
                unsigned status = __builtin_sys(id, data + 1, 1);
                return data[0]*100 + data[1]*10 + status;
            }
        )cpp"},
                                   options);
        auto image = buildImage(compilation, level != 0);
        unsigned calls = 0;
        vm::SystemCall sys{[](auto data) { return data.size(); },
                           [&](auto data) {
                               ++calls;
                               data[0] += 1;
                               return 3;
                           }};
        vm::Machine machine(std::move(image.program), {}, {{}, sys});
        for (int i = 0; i < 2; ++i) {
            machine.entryFrame()[1] = 1;
            CHECK(machine.execute() && machine.entryFrame()[0] == 893);
        }
        machine.entryFrame()[1] = 0;
        CHECK(machine.execute().fault == vm::Fault::system && calls == 4);
    }
    sequencing();
    conditions();
    captures();
    constantValues();
    constantConversions();
    constantOperators();
    constantInheritance();
    constantPointers();
    covariantDiagnostics();
    staticInitialization();
    constantMove();
    constantLambdas();
    constantCaptures();
    constantBindings();
    for (auto level : {0u, 1u, 2u}) {
        stateful(level);
        reentrantStatic(level);
    }
    check(R"cpp(
        #define TOWN "镇"
        const char name[] = "冰" TOWN "\0" u8"\U0001F9CA";
        int main() {
            const char* p = R"raw(寒\n)raw" "a";
            return sizeof(name) == 5 && name[0] == '冰' && name[1] == '\u9547'
                && name[2] == 0 && name[3] == 0x1f9ca && name[4] == 0
                && p[0] == '寒' && p[1] == '\\' && p[2] == 'n' && p[3] == 'a';
        }
    )cpp",
          1);
    check("int main(){int i=0; return i++ * 10 + ++i;}", 2);
    check("int main(){int x=1; if (0 && 3 / 0) return 1; return x ? 42 : 1/0;}", 42);
    check("int main(){double x=-0.0; return !x + (0.0/0.0 != x) * 2 + (1.0/x < 0);}", 4);
    check("int main(){return ((1<<63)/-1)==(1<<63) && (3<<65)==6;}", 1);
    check("int main(){int i=0; int a[2]={4,5}; a[i++] += ++i; return i * 100 + a[1];}", 206);
    check("int main(){char s[]=\"ab\\n\"; return s[2]+sizeof(s)+sizeof(int*);}", 15);
    check("int main(){int n=5; return sizeof(n++)+n;}", 6);
    check("int main(){int n=5; auto p=&n; unsigned a=(unsigned)p; *(int*)a=12; return n;}", 12);
    check("int main(){int a=1,b=2; int& c = b < a ? a : b; c*=3; return a*10+b;}", 16);
    check("int main(){int s=0; for(int n=0;n<6;++n){switch(n%3){case 0:s+=10;break;case "
          "1:continue;default:s+=1;}++s;}return s;}",
          26);
    check("constexpr int n=1+2; static_assert(n==3); int main(){int x[n]={1}; return x[0]+x[2];}", 1);
    check("int add(int,int=2); int add(int x,int y){return x+y;} int main(){return add(2);}", 4);
    check("int main(){int i=0; do{if(++i==2) continue;}while(i<5); return i;}", 5);
    check(R"cpp(
        int starts = 0;
        struct Team {
            int total;
            Team(int v) : total(v) { ++starts; }
            int add(int n) { return total += n; }
        };
        int turn(int n) { static Team state(n); return state.add(n); }
        int main(){int a=turn(3); int b=turn(7); return 100*starts+10*a+b;}
    )cpp",
          173);
    check(R"cpp(
        int objects = 0;
        struct Guard {
            Guard() { ++objects; }
            ~Guard() { --objects; }
            bool ok() const { return objects==1; }
        };
        int main(){
            int n=0;
            for (int i=0;i<4;i++) {
                if ((i&1) && Guard().ok()) n+=10;
                n+=objects;
            }
            return n;
        }
    )cpp",
          20);
    check(
        "struct A{int n=1; int add(int);}; int A::add(int x){return n+=x;} int main(){A a;return a.add(41);}",
        42);
    check("struct A{int n=2;}; int main(){A a[2]{{1},{4}}; A* p=a; return (++p)->n+a[0].n;}", 5);
    check(R"cpp(
        struct I { virtual int get() const = 0; };
        struct A : I { int x=3; int get() const override {return x;} };
        struct B : I { int y=9; int get() const override {return y;} };
        struct Both : A,B {};
        int read(const I& i){return i.get();}
        int main(){
            Both all;
            A& a=all;
            B& b=all;
            B* pb=&all;
            Both* source=static_cast<Both*>(pb);
            source->x=4;
            return 10*read(a)+read(b);
        }
    )cpp",
          49);
    check(R"cpp(
        struct Extra { int x=5; };
        struct Interface { virtual int f()=0; };
        struct Concrete : Extra,Interface { int f() override { return 42; } };
        int main(){Concrete c; Interface* p=&c; return p->f();}
    )cpp",
          42);
    reject("struct A{virtual int f()=0;}; int main(){A a;}", "abstract");
    reject("struct A final{}; struct B:A{}; int main(){}", "final");
    reject("struct A{}; struct B:virtual A{}; int main(){}", "virtual base");
    reject("struct A{int f() override{return 1;}};int main(){}", "override");
    reject("struct A{virtual int f() final{return 2;}};struct B:A{int f(){return 1;}};int main(){}", "final");
    reject("struct A{};struct B:A{}; struct C:A{};struct D:B,C{};int main(){D d;A& a=d;}", "ambiguous");
    reject("class A{int n;}; int main(){A a;return a.n;}", "inaccessible");
    reject("struct A{int f(){return 1;}}; int main(){const A a{};return a.f();}", "matching");
    reject("struct A{A a;}; int main(){}", "incomplete");
    reject("struct A{int n;}; int main(){A a{1,2};}", "too many");
    reject("struct A{A()=delete;}; int main(){A a;}", "deleted");
    reject("int main(){return missing;}", "undeclared");
    reject("int main(){int x=1;int x=2;}", "redeclaration");
    reject("int main(){const int x=1; x=2;}", "modifiable");
    reject("int f(int x){return x;} int main(){return f();}", "matching");
    reject("int main(){int a[-1];}", "bound");
    reject("int main(){break;}", "break");
    reject("int main(){return 1.2.3;}", "double");
    reject("int main(){static_assert(false,\"no\");}", "assertion failed");
    reject("int main(){return 3 + ;}", "expression");
    std::cout << "C++ pipeline checks passed\n";
}
