#include "bid.hpp"

extern Bid left(int readiness);
extern Bid right(int readiness);
extern int proposals;
extern int serial;

int players;
void init() { players = serial; }

int decide(int value) {
    if (players != 2) return -1;
    Bid a = left(value);
    Bid b = right(8 - value);
    Bid winner = a.score >= b.score ? a : b;
    return winner.slot * 10000 + winner.score * 100 + proposals;
}
