#include <advcc/link.hpp>
#include <advcc/runtime.hpp>

#include <array>
#include <iostream>
#include <string>

advcc::Image makeTeam() {
    const std::array<std::string, 1> offers{"offer"};
    const std::array<std::string, 1> decisions{"decide"};
    auto policy =
        advcc::compileObject({"policy.cpp", "int offer(){ static int count; return ++count; }"}, offers);
    auto team = advcc::compileObject({"team.cpp", R"(
        extern int left();
        extern int right();
        int decide() {
            int a = left();
            int b = right();
            return a * 10 + b;
        }
    )"},
                                     decisions);
    // Each binding names one instance. Both use the same compiled object.
    std::array plan{advcc::LinkInstance{"team", &team, {{"left", {"a", "offer"}}, {"right", {"b", "offer"}}}},
                    advcc::LinkInstance{"a", &policy}, advcc::LinkInstance{"b", &policy}};
    return advcc::buildImage(advcc::link(plan, {"team", "decide"}, 2));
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
