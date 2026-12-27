struct Turn {
    int number;
    int next = number + 1;
};
struct Board {
    constexpr int score(Turn t) const { return t.number * 10 + t.next; }
};
constexpr int current(const Turn& t) {
    return t.number;
}
constexpr int advance(Turn&& t) {
    return ++t.number;
}
constexpr int run(int n) {
    int once = current({++n});
    return once * 1000 + advance({n}) * 100 + Board{}.score({n});
}
static_assert(run(2) == 3434);
int main() {
    return run(4);
}
