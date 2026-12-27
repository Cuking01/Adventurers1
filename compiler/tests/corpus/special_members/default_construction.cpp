struct Quota {
    int amount = 5;
    Quota() = default;
    Quota(const Quota& other) : amount(other.amount + 1) {}
    Quota(Quota&& other) : amount(other.amount + 2) { other.amount = 0; }
};

struct Action {
    Quota cost;
    Action() = default;
    Action(const Action&) = default;
    Action(Action&&) = default;
};

int main() {
    Action source;
    Action copy(source);
    Action moved(static_cast<Action&&>(source));
    return source.cost.amount * 100 + copy.cost.amount * 10 + moved.cost.amount;
}
