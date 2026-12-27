#include "bid.hpp"

// The same decisions in one translation unit.
int turns;
int decide(int value) {
    ++turns;
    Bid a{1, value + turns + 2};
    Bid b{2, 8 - value + turns * 2 + 2};
    Bid winner = a.score >= b.score ? a : b;
    return winner.slot * 10000 + winner.score * 100 + 2 * turns;
}
