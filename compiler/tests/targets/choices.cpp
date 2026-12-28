struct Weights {
    template <class T> static constexpr int priority(T value);
};
template <class T> constexpr int Weights::priority(T value) {
    return int(value * 2);
}

constexpr int boost(int n) {
    return n + 4;
}
constexpr int scale(int n) {
    return n * 3;
}

union Rule {
    int cost;
    int (*apply)(int);
    const int* base;
};
constexpr int scores[] = {1, 7};
constexpr Rule rules[] = {{1}, {.apply = boost}, {.base = scores + 1}, {.apply = scale}};
struct Tile {
    int x, y;
};
union Target {
    int slot;
    int area[3];
    Tile tile;
};
constexpr Target aim(int turn) {
    Target pick{turn};
    if (turn == 0) {
        pick.tile.x = *rules[2].base;
        pick.tile.y = rules[0].cost;
    } else if (turn == 1) {
        for (int i = 0; i < 3; ++i)
            pick.area[i] = i + 1;
    }
    return pick;
}
static_assert(aim(0).tile.x == 7 && aim(1).area[2] == 3);
constinit Target previous = aim(2);
int decide(int n) {
    static unsigned step = 0;
    unsigned turn = step++ % 3;
    auto target = aim(turn);
    int bonus = turn == 0 ? previous.slot : turn == 1 ? previous.tile.x : previous.area[2];
    previous = target;
    int value = turn == 0 ? target.tile.y : turn == 1 ? target.area[1] : target.slot;
    auto f = rules[turn == 1 ? 3 : 1].apply;
    return 100 * turn + f(Weights::priority(value) + n) + bonus;
}
