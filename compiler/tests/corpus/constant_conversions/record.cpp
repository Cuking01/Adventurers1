struct Action {
    int target;
};
struct Offer {
    int value;
    constexpr operator Action() const { return {value + 2}; }
};
constexpr Action next(Offer o) {
    return o;
}
constexpr int run(Action a) {
    return a.target;
}
constexpr int run(int) {
    return -1;
}
constexpr Action start = Offer{5};
constexpr Action again(Offer o) {
    Action step(o);
    step = Offer{step.target};
    return step;
}
constexpr int score(int i) {
    Offer o{i};
    Action a = o;
    Action b(o);
    Action c = static_cast<Action>(o);
    const Action& view = o;
    return run(a) + run(b) + run(c) + run(o) + run(next(o)) + run(view) + run(again(o));
}
static_assert(start.target == 7);
static_assert(score(3) == 37);
int main() {
    return score(7) * 100 + start.target;
}
