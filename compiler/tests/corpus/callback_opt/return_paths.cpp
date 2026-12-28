using U = unsigned long long;
struct Choice {
    U* winner;
    U score;
    U* receiver;
};

Choice higher(U* a, U* b, U score) {
    if (*a > *b) return {a, score, a};
    return {b, score, b};
}
Choice lower(U* a, U* b, U score) {
    if (*a < *b) return {a, score, b};
    return {b, score, b};
}
using Query = Choice (*)(U*, U*, U);
Query table[] = {higher, lower};

U bonus(U value, U cost) {
    if (!cost) return value;
    return value / cost;
}
U step(U round, U* scores) {
    U index = round % 3;
    U other = (round >> 1) % 3;
    Choice pick = table[round & 1](scores + index, scores + other, round * 13);
    U before = *pick.winner;
    *pick.receiver += bonus(pick.score, before & 7);
    return before + *pick.winner * 31 + *pick.receiver;
}
int main() {
    U scores[] = {7, 8, 9}, state = 0;
    for (U i = 0; i < 128; ++i)
        state = state * 17 + step(i, scores);
    return static_cast<int>(state & 65535);
}
