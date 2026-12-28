#include <variant>

struct Action {
    int slot, priority;
};
struct Proposal {
    int slot, value;
    constexpr operator Action() const { return {slot, value * 2}; }
};
struct Focus {
    int& priority;
    constexpr operator int&() const { return priority; }
};
struct Waiting {};
struct Owner {
    int counter = 0;
};
struct Pending : Owner, std::variant<Waiting, Proposal> {
    int index() const { return -1; }
};
struct Read {
    int fallback;
    Action operator()(Waiting) const { return {0, fallback}; }
    Action operator()(Proposal p) const { return p.value > 0 ? p : Action{0, fallback}; }
};

using Policy = Proposal (*)(int);
Proposal quick(int n) {
    return {1, n + 1};
}
Proposal heavy(int n) {
    return {3, n * 2};
}
Policy rules[] = {quick, quick};
int bias[] = {1, 2};
int* current = bias;
int decide(int n) {
    static unsigned turn = 0;
    const unsigned i = turn++ & 1;
    Pending pending;
    auto offer = rules[i](n + *current);
    pending.emplace<1>(offer);
    auto action = std::visit(Read{n}, pending);
    rules[1 - i] = action.slot == 1 ? heavy : quick;
    (action.slot == 1 ? Focus{bias[1]} : bias[0]) += action.slot;
    current = &bias[1 - i];
    return 100 * action.slot + action.priority + *current;
}
