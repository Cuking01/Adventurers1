#include "advcc/runtime.hpp"
#include "advcc/ts.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <fstream>
#include <stdexcept>

namespace {
using namespace advcc;
using adventure::vm::Word;

void check(bool condition) {
    if (!condition) throw std::runtime_error("TS host binding mismatch");
}

// Inspect the lowering before inlining changes the call graph. Both arms of
// the recursive wrapper may run a SYS, but neither can invoke the collector itself.
void checkFrames(const Object& module) {
    unsigned seen = 0;
    for (const auto& f : module.module.functions) {
        bool pushed = false;
        for (const auto& n : f.nodes)
            if (n.kind == ir::Kind::call && module.module.functions.at(n.data).name == "__ts_push")
                pushed = true;
        if (f.name == "send" || f.name == "request") {
            check(!pushed);
            ++seen;
        } else if (f.name == "grow" || f.name == "decide") {
            check(pushed);
            ++seen;
        }
    }
    check(seen == 4);
}

void exercise(const Archive& gc, unsigned level) {
    CompileOptions options;
    options.optimization = level;
    std::array modules{ts::compileObject({"host.ts", R"(
        function send(buf: u64[], id: u64, steps: u64): u64 {
            if (steps !== 0) return send(buf, id, steps - 1);
            return __builtin_sys(id, buf);
        }
        function request(buf: u64[], id: u64): u64 {
            return send(buf, id, 2);
        }
        function grow(buf: u64[], id: u64): u64 {
            buf.push(2, 3);
            buf.pop();
            gc.collect();
            return id;
        }
        export function decide(id: u64): u64 {
            const buf: u64[] = [__bits(1.5)];
            const alias = buf;
            const status = __builtin_sys(grow(buf, id), buf);
            gc.collect();
            if (status !== 7 || alias.length !== 2 || __float(alias[0]) !== -0.25) return 0;
            if (request([], 1) !== 8) return 0;
            return alias[1];
        }
    )"}, options)};
    checkFrames(modules[0]);
    auto program = link(modules, {"decide", level}, std::span(&gc, 1));
    unsigned count = 0;
    constexpr Word sentinel = 0xfedcba9876543210ULL;
    Instance instance(buildImage(program, level != 0), {},
                      {{[](auto data) { return 1 + data.size(); },
                        [&](auto data) -> Word {
                            check(data.size() == 2 && data[0] == std::bit_cast<Word>(1.5) && data[1] == 2);
                            data[0] = std::bit_cast<Word>(-0.25);
                            data[1] = sentinel;
                            ++count;
                            return 7;
                        }},
                       {[](auto) { return 1; },
                        [&](auto data) -> Word {
                            check(data.empty());
                            ++count;
                            return 8;
                        }}});
    check(bool(instance.initialize()));
    for (unsigned n = 1; n <= 2; ++n) {
        check(bool(instance.run(std::array<Word, 1>{0})));
        check(instance.result() == sentinel && count == n * 2);
    }
    check(instance.run(std::array<Word, 1>{2}).fault == adventure::vm::Fault::system);
}

void arrayAccess(const Archive& gc, unsigned level) {
    CompileOptions options;
    options.optimization = level;
    std::array modules{ts::compileObject({"buffer.ts", R"(
        const cells: u64[] = [0, 0, 0];
        function send(a: u64): u64 {
            cells[0] = a;
            cells[1] = a + 1;
            cells[2] = a + 2;
            return __builtin_sys(0, cells) + cells[0];
        }
        function checked(a: u64): u64 {
            cells[0] = a;
            cells[1] = a + 1;
            cells[2] = a + 2;
            if (__builtin_sys(0, cells) !== 7) return 0;
            return cells[0];
        }
        function grow(alias: u64[]): u64 {
            alias.push(4, 5, 6, 7, 8, 9, 10);
            gc.collect();
            return 3;
        }
        export function decide(mode: u64): u64 {
            if (mode === 0) return send(17);
            if (mode === 3) return checked(17);
            if (mode === 1) {
                cells[0] = 20;
                cells[0] += grow(cells);
                return cells[0] + cells[9];
            }
            const pair: u64[] = [3, 4];
            const alias = pair;
            pair[1] = 9;
            if (mode === 2) alias.pop();
            if (mode === 4) {
                pair[0] = 1;
                alias.pop();
            } else if (mode !== 2) {
                return pair[1];
            }
            return pair[1];
        }
    )"}, options)};
    const auto& functions = modules[0].module.functions;
    for (auto name : {"send", "checked"}) {
        auto it = std::find_if(functions.begin(), functions.end(), [&](auto& f) { return f.name == name; });
        check(it != functions.end());
        // A status check still needs only one handle, length, backing
        // pointer and the actual output. Ignore unpromoted argument slots.
        check(std::count_if(it->nodes.begin(), it->nodes.end(), [&](const auto& n) {
            return n.kind == ir::Kind::load && it->nodes[n.inputs[0]].kind != ir::Kind::local;
        }) <= 4);
    }
    auto program = link(modules, {"decide", level}, std::span(&gc, 1));
    unsigned count = 0;
    Instance instance(buildImage(program, level != 0), {},
                      {{[](auto) { return 9; },
                        [&](auto data) -> Word {
                            check(data.size() == 3 && data[0] == 17 && data[1] == 18 && data[2] == 19);
                            data[0] = 100;
                            ++count;
                            return 7;
                        }}});
    check(bool(instance.initialize()));
    check(bool(instance.run(std::array<Word, 1>{0})) && instance.result() == 107 && count == 1);
    check(bool(instance.run(std::array<Word, 1>{3})) && instance.result() == 100 && count == 2);
    check(bool(instance.run(std::array<Word, 1>{1})) && instance.result() == 33);
    check(bool(instance.run(std::array<Word, 1>{5})) && instance.result() == 9);
    for (Word mode : {2, 4}) {
        Instance trap(buildImage(program, level != 0));
        check(bool(trap.initialize()));
        auto result = trap.run(std::array<Word, 1>{mode});
        check(result.fault == adventure::vm::Fault::trap && result.trapCode == 17);
    }
}
} // namespace

int main(int argc, char** argv) {
    check(argc == 3);
    for (int i = 1; i < argc; ++i) {
        std::ifstream input(argv[i], std::ios::binary);
        auto gc = advcc::readArchive(input);
        for (unsigned level : {0, 1, 2}) {
            exercise(gc, level);
            arrayAccess(gc, level);
        }
    }
}
