#include "rules.hpp"

static int turns;
template <int Factor> static int advance(int n) {
    return n + Factor * ++turns;
}
constexpr int increments[] = {3, 1, 2};
// Both functions are referenced only through the exported table.
extern const Table rules;
constexpr Table rules{{&Energy::total}, {&advance<2>}, increments + 1, increments + 3, "tick"};
