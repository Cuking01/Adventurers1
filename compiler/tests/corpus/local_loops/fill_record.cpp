using U = unsigned long long;
template <unsigned N> struct Deck {
    U base;
    U cost[N];
};

U strategy(U x, U y) {
    Deck<5> c{x, {}};
    for (U i = 0; i < 5; ++i)
        c.cost[i] = (x >> (i * 8)) & 255;
    return c.base + c.cost[y % 5];
}

int main() {
    U result = ~0ULL;
    for (U i = 0; i < 20; ++i)
        result = result * 17 + strategy(result, i);
    return int(result & 65535);
}
