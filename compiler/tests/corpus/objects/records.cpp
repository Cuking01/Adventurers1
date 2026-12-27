struct Action {
    int actor;
    int target;
    int priority;
};

Action best(Action a, Action b) {
    if (a.priority >= b.priority) return a;
    return b;
}

int main() {
    Action a{1, 2, 10};
    Action b{3, 4, 25};
    Action winner = best(a, b);
    winner.target = 5;
    return winner.actor * 100 + winner.target * 10 + b.target;
}
