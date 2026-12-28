int live = 0, calls = 0;
struct Action {
    int score;
    Action(int n) : score(n) { ++live; }
    Action(const Action&) = delete;
    Action(Action&&) = delete;
    ~Action() { --live; }
};
struct Plan {
    int amount;
    operator Action() const {
        ++calls;
        return Action(amount);
    }
};
Action choose(Plan p) {
    return p;
}
int inspect(Action a) {
    return live * 10 + a.score;
}
int exercise() {
    Action a = Plan{3};
    const Action& b = Plan{5};
    Action&& c = Plan{7};
    if (live != 3) return -1;
    int result = inspect(Plan{4});
    if (live != 3 || result != 44) return -2;
    Action d = choose(Plan{6});
    return a.score + b.score + c.score + d.score + live * 100;
}
int main() {
    int n = exercise();
    if (live != 0 || calls != 5) return -3;
    return n;
}
