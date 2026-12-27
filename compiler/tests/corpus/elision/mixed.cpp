int alive = 0;

struct Action {
    int value;
    Action(int v) : value(v) { ++alive; }
    Action(const Action& a) : value(a.value + 1) { ++alive; }
    ~Action() { --alive; }
};

int read(Action value) { return alive * 10 + value.value; }

int pick(bool copy) {
    Action saved(4);
    return read(copy ? saved : Action(7));
}

int main() {
    int a = pick(false);
    int b = pick(true);
    return a * 100 + b + alive;
}
