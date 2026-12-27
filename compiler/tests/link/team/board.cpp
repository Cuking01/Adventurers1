#include "policy.hpp"

U pool[] = {3, 17, 7, 0};
static U turns;
U initialBias() {
    static U bias = pool[2] + 11;
    return bias;
}
U common(U x) {
    turns += 3;
    return x ^ turns;
}
