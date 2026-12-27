#include "advcc/image.hpp"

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
            throw std::runtime_error("unexpected diagnostic: " + std::string(e.what()));
        return;
    }
    throw std::runtime_error("expected a diagnostic: " + std::string(expected));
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
        return Source{"mock", "int step(int);"};
    };
    options.systems = {{"step", {Type::i64}, Type::i64}};
    auto image = buildImage(compile({"decisions.cpp", src}, options), level != 0);
    CHECK(image.initializer != ir::none);
    CHECK(image.arguments == std::vector<Type>{Type::i64} && image.result == Type::i64);
    for (int i = 0; i < 2; ++i) {
        Word count = 0;
        vm::SystemCall step{1, 1, 3, [&](auto args, auto result) {
                                result[0] = args[0] + ++count;
                                return true;
                            }};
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
    for (auto level : {0u, 1u, 2u})
        stateful(level);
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
