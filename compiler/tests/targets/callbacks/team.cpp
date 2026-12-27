#include "rules.hpp"

extern const Table left;
extern const Table right;

int apply(const Table& rules, const Unit& unit, int n) {
    auto score = rules.score.action;
    int extra = rules.first[1] - int(rules.last - rules.first);
    return rules.update.action((unit.*score)(n)) + extra;
}
int decide(int n) {
    if (left.first == right.first || left.name == right.name) return -1;
    if (*left.first != 1 || right.name[2] != 'c') return -2;
    Unit first{{1}, {3}}, second{{2}, {1}};
    int a = apply(left, first, n);
    int b = apply(right, second, n);
    // Only the first instance takes an additional step each decision.
    int c = apply(left, first, n);
    return a * 10000 + b * 100 + c;
}
