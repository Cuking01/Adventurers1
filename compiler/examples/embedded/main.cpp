#include <advcc/link.hpp>
#include <advcc/runtime.hpp>

#include <array>
#include <iostream>

advcc::Image makeTeam() {
    std::array objects{
        advcc::compileObject({"team.cpp", R"(
            int left();
            int right();
            int decide() {
                int a = left();
                int b = right();
                return a * 10 + b;
            }
        )"}),
        advcc::compileObject({"policy.cpp", R"(
            template<int Slot> int offer() { static int count; return ++count; }
            int left() { return offer<0>(); }
            int right() { return offer<1>(); }
        )"})};
    return advcc::buildImage(advcc::link(objects, {"decide", 2}));
}

int main() {
    // All source buffers and intermediate objects are gone at this point.
    advcc::Instance strategy(makeTeam());
    if (!strategy.initialize()) return 1;
    for (unsigned expected : {11u, 22u, 33u}) {
        if (!strategy.run() || strategy.result() != expected) return 2;
        std::cout << *strategy.result() << '\n';
    }
}
