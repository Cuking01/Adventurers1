using U = unsigned long long;
using Score = U (*)(U);

U state = 1;
U first(U index) {
    state += index;
    return state * 13;
}
U second(U index) {
    state = state * 17 + index;
    return state >> 3;
}
Score rates[]{first, second, first, first, second};

U choose(U occupied) {
    U best = 0;
    for (U i = 0; i < 5; ++i) {
        if (occupied & (1ULL << i)) {
            U score = rates[i](i);
            if (score > best) best = score;
        }
    }
    return best;
}

int main() {
    U result = 0;
    for (U turn = 0; turn < 64; ++turn) {
        rates[turn % 5] = (state & 1) ? first : second;
        // All five-slot masks, with and without an out-of-range high bit.
        U selected = choose(turn | ((turn >> 5) << 63));
        result = result * 7 + selected;
    }
    return int((result ^ state) & 65535);
}
