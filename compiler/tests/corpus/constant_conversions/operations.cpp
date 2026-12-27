struct Rank {
    int n;
    constexpr operator int() const { return n; }
};
constexpr int bonus[] = {1, 3, 8};
constexpr int gain(Rank rank) {
    int out = 0;
    out = rank;
    out += rank;
    switch (rank) {
    case 2:
        return out + bonus[rank];
    default:
        return -rank;
    }
}
static_assert(gain(Rank{2}) == 12);
static_assert(gain(Rank{1}) == -1);
static_assert(Rank{1} + Rank{2} == 3);
int main() {
    return bonus[Rank{0}] + gain(Rank{2});
}
