#include <new>
int alive = 0;
struct Box {
    int n;
    Box(int v) : n(v) { ++alive; }
    ~Box() { --alive; }
};

int main() {
    Box local(2);
    int sum = local.n;
    local.~Box();
    auto* p = new (&local) Box(9);
    if (&local != p || alive != 1) return -1;
    sum += p->n;
    p->~Box();
    new (p) Box{4};
    return sum * 10 + local.n;
}
