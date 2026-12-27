#include "rules.hpp"

int turns;
template <int Factor> int advance(int n) {
    return n + Factor * ++turns;
}
constexpr int increments[] = {3, 1, 2};
// Both functions are referenced only through the exported table.
constexpr Table rules{{&Energy::total}, {&advance<2>}, increments + 1, increments + 3, "tick"};
