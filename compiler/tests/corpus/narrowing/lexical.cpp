const int value = 2;
int score(int level) {
    int value = 3;
    const int cost = 4;
    const auto extra = cost + 2;
    constexpr int total = cost + extra;
    constexpr int count = sizeof(value) / sizeof(int);
    constexpr int width = sizeof(level) / sizeof(int);
    unsigned n{cost * 2 + extra};
    {
        const int cost = 5;
        double scale{cost + extra};
        n += unsigned(scale);
    }
    int charge = value;
    charge = {count + width};
    return int(n) + total + charge + level;
}
int main() {
    return score(1);
}
