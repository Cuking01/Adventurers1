#include "advcc/runtime.hpp"
#include "advcc/ts.hpp"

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

void exercise(const Archive& gc, unsigned level) {
    CompileOptions options;
    options.optimization = level;
    std::array modules{ts::compileObject({"host.ts", R"(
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
            if (__builtin_sys(1, []) !== 8) return 0;
            return alias[1];
        }
    )"}, options)};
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
} // namespace

int main(int argc, char** argv) {
    check(argc == 3);
    for (int i = 1; i < argc; ++i) {
        std::ifstream input(argv[i], std::ios::binary);
        auto gc = advcc::readArchive(input);
        for (unsigned level : {0, 1, 2}) exercise(gc, level);
    }
}
