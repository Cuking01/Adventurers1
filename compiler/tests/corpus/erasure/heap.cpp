#include <functional>
#include <utility>
int live = 0;
struct State {
    int slots[7]{};
    explicit State(int s) { slots[0] = s; ++live; }
    State(const State& s) { slots[0] = s.slots[0]; ++live; }
    ~State() { --live; }
    int operator()(int a) { return slots[0] += a; }
};
int main() {
    int result = 0;
    {
        std::function<int(int)> a(State(8));
        auto b = a;
        auto c = std::move(a);
        b(2);
        c(3);
        result = b(1) + c(3);
        c = nullptr;
        if (live != 1) return -1;
    }
    if (live) return -2;
    return result;
}
