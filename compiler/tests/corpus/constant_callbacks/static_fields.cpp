using Action = int (*)(int);
struct Team {
    Action slot;
    static constexpr int select(int n) { return n + 1; }
};
constexpr int run() {
    Team team{nullptr};
    auto entry = &team.slot;
    *entry = team.select;
    auto action = team.slot;
    return (*entry)(4) + action(3);
}
static_assert(run() == 9);
int main() {
    return run();
}
