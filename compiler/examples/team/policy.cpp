#include "bid.hpp"

extern int serial;
extern int proposals;
extern int bonus;

int slot;
int turns;
void init() { slot = ++serial; }

Bid suggest(int readiness) {
    ++turns;
    ++proposals;
    return Bid{slot, readiness + turns * slot + bonus};
}
