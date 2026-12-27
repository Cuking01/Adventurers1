template <class T, int N> struct Attack {
    T score = N;
};
template <class T, int N> struct Shield {
    T score = N + 1;
};

template <template <class, int> class... Buffs> int accumulate(Buffs<int, 3>... items) {
    return (0 + ... + items.score);
}
template <template <class, int> class... Buffs> int initial() {
    return (0 + ... + Buffs<int, 3>{}.score);
}

int main() {
    return 10 * initial<Attack, Shield>() + initial<>() + accumulate(Shield<int, 3>{}, Attack<int, 3>{});
}
