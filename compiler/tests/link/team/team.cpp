#include "policy.hpp"

namespace first {
extern Offer offer(U);
}
namespace second {
extern Offer offer(U);
}

static U turns;
U decide() {
    U x = ++turns * 12345678901234567ULL;
    Offer a = first::offer(x);
    Offer b = second::offer(x ^ (x >> 13));
    if (a.turns == b.turns || a.follow == b.follow || a.budget != b.budget || b.budget != &pool[1]) return 0;
    U left = a.follow(a.score);
    U right = b.follow(b.score);
    if (x & 4) ++*a.turns;
    return left * 73 + right * 13 + *a.turns * 19 + *b.turns + *a.budget;
}
