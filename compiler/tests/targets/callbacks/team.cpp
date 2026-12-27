#include "rules.hpp"

extern const Table left;
extern const Table right;

int apply(const Table& rules, const Unit& unit, int n) {
    auto score = rules.score.action;
    return rules.update.action((unit.*score)(n));
}
int decide(int n) {
    Unit first{{1}, {3}}, second{{2}, {1}};
    int a = apply(left, first, n);
    int b = apply(right, second, n);
    // Only the first instance takes an additional step each decision.
    int c = apply(left, first, n);
    return a * 10000 + b * 100 + c;
}
