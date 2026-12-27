constexpr int increase(int base) {
    int level = 1;
    auto bonus = [=, &level](int step) {
        auto apply = [&](int extra) {
            level += step;
            return base * level + extra;
        };
        return apply(2);
    };
    int first = bonus(3);
    return first * 100 + bonus(2);
}
static_assert(increase(3) == 1420);
int main() {
    return increase(4);
}
