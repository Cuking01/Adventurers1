#include <type_traits>

int alive, copied, assigned;
struct Box {
    int n;
    explicit Box(int number) : n(number) { ++alive; }
    Box(const Box& b) : n(b.n) { ++alive; ++copied; }
    Box& operator=(const Box& b) { n = b.n; ++assigned; return *this; }
    ~Box() { --alive; }
};

union Wrapper {
    int unused;
    Box item;
    explicit Wrapper(int n) : item(n) {}
    Wrapper(const Wrapper& w) : item(w.item) {}
    Wrapper& operator=(const Wrapper& w) { item = w.item; return *this; }
    ~Wrapper() { item.~Box(); }
};
static_assert(std::is_copy_constructible_v<Wrapper>);
static_assert(std::is_copy_assignable_v<Wrapper>);
int main() {
    int result;
    {
        Wrapper x{14};
        Wrapper y{x};
        Wrapper z{0};
        z = y;
        if (alive != 3 || copied != 1 || assigned != 1) return 1;
        result = x.item.n + y.item.n + z.item.n;
    }
    return alive == 0 ? result : 2;
}
