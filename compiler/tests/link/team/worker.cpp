#include "policy.hpp"

#ifndef WORKER
#define WORKER hero
#endif
namespace WORKER {
template <U Weight> U rate(U x) {
    static U count;
    return x * Weight + ++count;
}

struct Scorer {
    virtual U score(U x) const { return x; }
};
struct Weighted : Scorer {
    U bias;
    Weighted(U n) : bias(n) {}
    U score(U x) const override { return (x * 5) ^ bias; }
};

static U opening();
static Weighted scorer(initialBias() + opening());
static Scorer* target = &scorer;
static U turns;
static U* budget = &pool[1];
static Rate callbacks[] = {rate<7>, rate<17>, common};

// Both addresses must already be initialized when the earlier global
// constructor runs, including the callback imported from the board.
static U opening() {
    return callbacks[2] == common && budget ? *budget : 99;
}

Offer offer(U x) {
    U phase = (++turns + x) % 3;
    U cost = target->score(x) + *budget;
    U score = callbacks[phase](cost);
    ++*budget;
    return Offer{score, &turns, budget, callbacks[0]};
}
} // namespace WORKER
