struct Limit {
    int* position;
    constexpr int* operator()() const { return position; }
};
struct Range {
    Limit begin, end;
};
constexpr int select(int a) {
    int scores[]{a, a + 1, a + 2};
    Range range{{scores}, {scores + 3}};
    for (int& n : range)
        n += 4;
    return scores[0] * 100 + scores[1] * 10 + scores[2];
}
static_assert(select(1) == 567);
int main() {
    return select(3);
}
