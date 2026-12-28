#include "bid.hpp"

extern int serial;
extern int proposals;
extern int bonus;

struct Policy {
    int slot;
    int turns;
    Bid suggest(int readiness) {
        ++turns;
        ++proposals;
        return Bid{slot, readiness + turns * slot + bonus};
    }
};

static Policy first{++serial, 0};
static Policy second{++serial, 0};

Bid left(int x) { return first.suggest(x); }
Bid right(int x) { return second.suggest(x); }
