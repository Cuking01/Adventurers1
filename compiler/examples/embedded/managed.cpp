#include <advcc/runtime.hpp>
#include <advcc/ts.hpp>

#include <array>
#include <bit>
#include <fstream>
#include <iostream>

int main(int argc, char** argv) {
    if (argc != 2) return 1;
    std::ifstream file(argv[1], std::ios::binary);
    if (!file) return 2;
    std::array libraries{advcc::readArchive(file)};
    std::array modules{advcc::ts::compileObject({"strategy.ts", R"(
        const state = {turn: 0};
        export function decide(): number {
            state.turn += 1;
            return state.turn * 11;
        }
    )"})};
    auto program = advcc::link(modules, {"decide", 2}, libraries);
    advcc::Instance strategy(advcc::buildImage(program));
    if (!strategy.initialize()) return 3;
    for (double expected : {11.0, 22.0, 33.0}) {
        if (!strategy.run() || !strategy.result()) return 4;
        const auto result = std::bit_cast<double>(*strategy.result());
        if (result != expected) return 5;
        std::cout << result << '\n';
    }
}
