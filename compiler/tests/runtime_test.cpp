#include "advcc/runtime.hpp"

#include <array>
#include <stdexcept>
#include <string>

using namespace advcc;
namespace vm = adventure::vm;

#define CHECK(expr)                                                                                          \
    do {                                                                                                     \
        if (!(expr)) throw std::runtime_error(std::string("line ") + std::to_string(__LINE__) + ": " #expr); \
    } while (false)

namespace {
using ir::Type;
using vm::Word;

template <class Exception = std::invalid_argument> void reject(auto action) {
    try {
        action();
        CHECK(false);
    } catch (const Exception&) {
    }
}

Image script() {
    using enum vm::Op;
    using vm::absolute;
    using vm::Instruction;
    using vm::local;
    Image img;
    img.program = {{{MOV, local(1), absolute(1)},
                    Instruction::sys(0, 0),
                    {MOV, absolute(1), local(0)},
                    RET,
                    {ADD, local(4), local(1), local(2)},
                    Instruction::sys(0, 3),
                    {ADD, local(0), local(3), absolute(1)},
                    {ADD, absolute(1), absolute(1), vm::imm(1)},
                    RET},
                   {{0, 2}, {4, 5}},
                   {40},
                   1};
    img.initializer = 0;
    img.arguments = {Type::i64, Type::i64};
    img.result = Type::i64;
    img.systems = {{"increment", {Type::i64}, Type::i64, true}};
    img.names = {"init", "decide"};
    return img;
}

Binding increment() {
    return {script().systems[0], {1, 1, 2, [](auto args, auto result) {
                                      result[0] = args[0] + 1;
                                      return true;
                                  }}};
}

void checkBindings() {
    auto img = script();
    auto bad = [&](auto change) {
        auto b = increment();
        change(b);
        reject([&] { Instance instance(img, {}, {b}); });
    };
    bad([](Binding& b) { b.signature.name = "different"; });
    bad([](Binding& b) { b.signature.arguments = {Type::u64}; });
    bad([](Binding& b) { b.signature.result = Type::u64; });
    bad([](Binding& b) { b.signature.stable = false; });
    bad([](Binding& b) { ++b.callback.arguments; });
    bad([](Binding& b) { ++b.callback.results; });
    bad([](Binding& b) { b.callback.cost = 0; });
    bad([](Binding& b) { b.callback.invoke = {}; });
    reject([&] { Instance instance(img); });
    reject([&] { Instance instance(img, {}, {increment(), increment()}); });
    // An implementation can offer stronger guarantees than the image assumes.
    img.systems[0].stable = false;
    Instance valid(img, {}, {increment()});
    CHECK(valid.initialize());
    auto badImage = [&](auto change) {
        auto copy = img;
        change(copy);
        reject([&] { Instance invalid(copy, {}, {increment()}); });
    };
    badImage([](Image& i) { i.initializer = 2; });
    badImage([](Image& i) { i.initializer = i.program.entry; });
    badImage([](Image& i) { i.program.entry = 2; });
    badImage([](Image& i) { i.program.functions.back().slots = 2; });
    badImage([](Image& i) { i.arguments[0] = Type::unit; });
    badImage([](Image& i) { i.arguments.resize(6, Type::i64); });
}

void calls() {
    auto img = script();
    img.systems[0].stable = false;
    auto callback = increment();
    callback.signature.stable = false;
    Instance* active = nullptr;
    int calls = 0;
    callback.callback.invoke = [&](auto args, auto out) {
        CHECK(active->phase() == (!calls ? Phase::initialization : Phase::decision));
        CHECK(active->initialize().fault == vm::Fault::reentry);
        CHECK(active->run(std::array<Word, 2>{999, 999}).fault == vm::Fault::reentry);
        CHECK(!active->result());
        out[0] = args[0] + 1;
        return ++calls != 4;
    };
    Instance instance(img, {.budget = 6}, {callback});
    active = &instance;
    reject<std::logic_error>([&] { (void)instance.run(); });
    CHECK(instance.initialize(5) && instance.phase() == Phase::idle && calls == 1);
    CHECK(instance.initialize() && !instance.result() && calls == 1);
    CHECK(instance.memory()[1] == 41);
    CHECK(instance.run(std::array<Word, 2>{5, 7}).remaining == 0);
    CHECK(instance.result() == 54 && instance.memory()[1] == 42);
    reject([&] { (void)instance.run(); });
    CHECK(!instance.result());
    CHECK(instance.run(instance.memory().subspan(2, 2))); // copy [last result,first arg] one cell right
    CHECK(instance.result() == 54 + 5 + 1 + 42 && calls == 3);
    CHECK(instance.run(std::array<Word, 2>{3, 2}).fault == vm::Fault::system);
    CHECK(!instance.result() && instance.phase() == Phase::idle && instance.memory()[1] == 43);
    CHECK(instance.run(std::array<Word, 2>{3, 2}) && instance.result() == 49);
    CHECK(instance.initialize() && instance.result() == 49 && calls == 5);
}

void initialization() {
    Instance failed(script(), {}, {increment()});
    CHECK(failed.initialize(4).fault == vm::Fault::budget); // state was written, but RET did not run
    CHECK(failed.memory()[1] == 41);
    CHECK(failed.initialize(100).fault == vm::Fault::budget);
    CHECK(failed.run().fault == vm::Fault::budget);
    CHECK(failed.memory()[1] == 41 && !failed.result() && failed.phase() == Phase::idle);

    Instance independent(script(), {}, {increment()});
    CHECK(independent.memory()[1] == 40 && independent.initialize());
    CHECK(independent.memory()[1] == 41);

    Image empty;
    empty.program = {{vm::Op::RET}, {{0, 0}}, {}};
    Instance noInit(empty);
    CHECK(noInit.initialize(0) && noInit.run() && !noInit.result());
}
} // namespace

int main() {
    checkBindings();
    calls();
    initialization();
}
