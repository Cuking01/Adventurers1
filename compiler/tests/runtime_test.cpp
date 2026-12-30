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
    img.program = {{{MOV, local(1), absolute(vm::globalBase)},
                    Instruction::sys(local(0), vm::imm(0), vm::imm(vm::globalBase + 2), vm::imm(1)),
                    {MOV, absolute(vm::globalBase), local(0)},
                    RET,
                    {ADD, local(4), local(1), local(2)},
                    Instruction::sys(local(3), vm::imm(0), vm::imm(vm::globalBase + 5), vm::imm(1)),
                    {ADD, local(0), local(3), absolute(vm::globalBase)},
                    {ADD, absolute(vm::globalBase), absolute(vm::globalBase), vm::imm(1)},
                    RET},
                   {{0, 2}, {4, 5}},
                   {40},
                   1};
    img.initializer = 0;
    img.arguments = {Type::i64, Type::i64};
    img.result = Type::i64;
    img.names = {"init", "decide"};
    return img;
}

Binding increment() {
    return {[](auto) { return 2; }, [](auto buffer) { return buffer[0] + 1; }};
}

void checkBindings() {
    auto img = script();
    auto bad = [&](auto change) {
        auto b = increment();
        change(b);
        reject([&] { Instance instance(img, {}, {b}); });
    };
    bad([](Binding& b) { b.cost = {}; });
    bad([](Binding& b) { b.invoke = {}; });
    Instance missing(img);
    CHECK(missing.initialize().fault == vm::Fault::system);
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

void sharedBindings() {
    struct State {
        Word fee, delta, count = 0;
    };
    vm::SharedCall handler{
        [](const void* context, std::span<const Word>) { return static_cast<const State*>(context)->fee; },
        [](void* context, std::span<Word> data) {
            auto& state = *static_cast<State*>(context);
            ++state.count;
            return data[0] + state.delta;
        }};
    auto table = std::make_shared<const vm::CallTable>(std::vector{handler});
    State x{2, 1}, y{4, 10};
    auto image = script();
    reject([&] { Instance missing(image, {}, nullptr, &x); });
    auto bad = image;
    bad.program.entry = 10;
    reject([&] { Instance invalid(bad, {}, table, &x); });

    Instance first(image, {.budget = 8}, table, &x);
    Instance second(image, {.budget = 8}, table, &y);
    table.reset(); // Each instance keeps a reference.
    CHECK(first.initialize().remaining == 3 && second.initialize().remaining == 1);
    CHECK(x.count == 1 && y.count == 1);
    std::array<Word, 2> args{5, 7};
    CHECK(second.run(args).remaining == 0 && second.result() == 72);
    CHECK(first.run(args).remaining == 2 && first.result() == 54);
    x.fee = 8;
    CHECK(first.run(args).fault == vm::Fault::budget);
    CHECK(second.run(args) && second.result() == 73);
    CHECK(x.count == 2 && y.count == 3);
}

void calls() {
    auto img = script();
    auto callback = increment();
    Instance* active = nullptr;
    int calls = 0;
    callback.invoke = [&](auto args) {
        CHECK(active->phase() == (!calls ? Phase::initialization : Phase::decision));
        CHECK(active->initialize().fault == vm::Fault::reentry);
        CHECK(active->run(std::array<Word, 2>{999, 999}).fault == vm::Fault::reentry);
        CHECK(!active->result());
        if (++calls == 4) throw vm::RejectCall{};
        return args[0] + 1;
    };
    Instance instance(img, {.budget = 6}, {callback});
    active = &instance;
    reject<std::logic_error>([&] { (void)instance.run(); });
    CHECK(instance.initialize(5) && instance.phase() == Phase::idle && calls == 1);
    CHECK(instance.initialize() && !instance.result() && calls == 1);
    CHECK(instance.memory()[adventure::vm::globalBase] == 41);
    CHECK(instance.run(std::array<Word, 2>{5, 7}).remaining == 0);
    CHECK(instance.result() == 54 && instance.memory()[adventure::vm::globalBase] == 42);
    reject([&] { (void)instance.run(); });
    CHECK(!instance.result());
    CHECK(instance.run(
        instance.memory().subspan(vm::globalBase + 1, 2))); // copy [last result,first arg] one cell right
    CHECK(instance.result() == 54 + 5 + 1 + 42 && calls == 3);
    CHECK(instance.run(std::array<Word, 2>{3, 2}).fault == vm::Fault::system);
    CHECK(!instance.result() && instance.phase() == Phase::idle &&
          instance.memory()[adventure::vm::globalBase] == 43);
    CHECK(instance.run(std::array<Word, 2>{3, 2}).fault == vm::Fault::system);
    CHECK(instance.initialize().fault == vm::Fault::system && !instance.result() && calls == 4);
}

void initialization() {
    Instance failed(script(), {}, {increment()});
    CHECK(failed.initialize(4).fault == vm::Fault::budget); // state was written, but RET did not run
    CHECK(failed.memory()[adventure::vm::globalBase] == 41);
    CHECK(failed.initialize(100).fault == vm::Fault::budget);
    CHECK(failed.run().fault == vm::Fault::budget);
    CHECK(failed.memory()[adventure::vm::globalBase] == 41 && !failed.result() &&
          failed.phase() == Phase::idle);

    Instance independent(script(), {}, {increment()});
    CHECK(independent.memory()[adventure::vm::globalBase] == 40 && independent.initialize());
    CHECK(independent.memory()[adventure::vm::globalBase] == 41);

    Image empty;
    empty.program = {{vm::Op::RET}, {{0, 0}}, {}};
    Instance noInit(empty);
    CHECK(noInit.initialize(0) && noInit.run() && !noInit.result());
}
} // namespace

int main() {
    checkBindings();
    sharedBindings();
    calls();
    initialization();
}
