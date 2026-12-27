#include <new>

int alive = 0;
struct Action {
    int cost;
    Action(int n) : cost(n) { ++alive; }
    ~Action() { --alive; }
};
Action* initial = new Action(7);

int main() {
    if (alive != 1) return -1;
    int sum = initial->cost;
    for (int n = 1; n <= 15; ++n) {
        Action* a = new Action{n};
        sum += a->cost;
        if (alive != 2) return -2;
        delete a;
    }
    delete initial;
    initial = nullptr;
    delete initial;
    return sum * 10 + alive;
}
