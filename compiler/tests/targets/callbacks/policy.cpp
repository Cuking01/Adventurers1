#include "rules.hpp"

int turns;
template <int Factor> int advance(int n) {
    return n + Factor * ++turns;
}
// Both functions are referenced only through the exported table.
constexpr Table rules{{&Energy::total}, {&advance<2>}};
