#include "advcc/analysis.hpp"
#include <stdexcept>
#include <string>

using namespace advcc::ir;
#define CHECK(expr)                                                                                          \
    do {                                                                                                     \
        if (!(expr)) throw std::runtime_error(std::string("line ") + std::to_string(__LINE__) + ": " #expr); \
    } while (false)
namespace {
void reject(const Module& m) {
    try {
        verify(m);
    } catch (const std::invalid_argument&) {
        return;
    }
    throw std::runtime_error("invalid module accepted");
}

// entry -> header -> left/right -> join -> header or exit
Module graph() {
    Module m;
    auto& f = m.functions.emplace_back("demo", Type::i64);
    for (int i = 0; i < 6; ++i)
        f.addBlock();
    const Id a = f.parameter(0, Type::i64);
    const Id x = f.parameter(1, Type::i64);
    const Id y = f.parameter(4, Type::i64);
    f.jump(0, 1, {a});
    f.branch(1, x, {2}, {3});
    Id plus = f.compute(2, Op::ADD, Type::i64, {x, a});
    Id minus = f.compute(3, Op::SUB, Type::i64, {x, a});
    f.jump(2, 4, {plus});
    f.jump(3, 4, {minus});
    f.branch(4, y, {1, {y}}, {5});
    f.ret(5, y);
    return m;
}
} // namespace

int main() {
    const auto m = graph();
    verify(m);
    const CFG cfg(m.functions[0]);
    CHECK(cfg.idom == std::vector<Id>({0, 0, 1, 1, 1, 4, none}));
    CHECK(cfg.dominates(1, 5) && !cfg.dominates(2, 5));
    CHECK(!cfg.dominates(6, 6) && cfg.position[6] == none);
    CHECK(dump(m).find("ADD %1 %0") != std::string::npos);
    auto bad = [&](auto change) {
        auto copy = m;
        change(copy.functions.front());
        reject(copy);
    };
    bad([](auto& f) { f.blocks[1].end.yes.block = 0; });
    bad([](auto& f) { f.blocks[1].end.yes.block = 999; });
    bad([](auto& f) { f.blocks[2].end.yes.arguments = {4}; }); // sibling definition
    bad([](auto& f) { f.blocks[2].end.yes.arguments.clear(); });
    bad([](auto& f) { f.blocks[3].end.yes.arguments = {none}; });
    bad([](auto& f) { f.blocks[4].end.value = 3; });
    bad([](auto& f) { f.nodes[3].inputs[0] = 3; }); // use before def
    bad([](auto& f) { f.nodes[3].op = Op::CMOV; });
    bad([](auto& f) { f.nodes[3].op = Op::JZ; });
    bad([](auto& f) { f.nodes[3].op = Op::LOP3; });
    bad([](auto& f) { f.nodes[3].type = Type::f64; });
    bad([](auto& f) { f.nodes[3] = {Kind::global, Type::pointer, 1}; });
    bad([](auto& f) { f.nodes[3] = {Kind::call, Type::i64, 0, {}}; });
    bad([](auto& f) { f.nodes[3] = {Kind::callIndirect, Type::i64, 0, {1}}; });
    bad([](auto& f) { f.blocks[5].end = {}; });
    bad([](auto& f) { f.blocks[5].end.value = none; });
    bad([](auto& f) { f.blocks[5].code.push_back(3); });
    bad([](auto& f) { f.blocks.clear(); });
    reject({});

    // A generated linear chain doesn't require recursive host stack space.
    Module deep;
    auto& d = deep.functions.emplace_back("chain");
    for (Id i = 0; i < 24000; ++i)
        d.jump(i, d.addBlock());
    d.ret(24000);
    verify(deep);
}
