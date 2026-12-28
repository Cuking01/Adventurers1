#include <functional>

struct Slot {
    int n;
};
struct Marker {
    int owner;
};
struct Actor : Marker, Slot {};

int main() {
    Actor actor{{1}, {4}};
    auto target = [&]() -> Actor& { return actor; };
    Slot& slot = std::invoke_r<Slot&>(target);
    slot.n += 2;
    const int& n = std::invoke_r<const int&>([&] { return std::cref(actor.n); });
    if (&n != &actor.n) return -1;
    int queue[2] = {n, actor.owner};
    using Queue = int[2];
    Queue& chosen = std::invoke_r<Queue&>([&]() -> Queue& { return queue; });
    chosen[1]++;
    return n * 100 + queue[0] * 10 + queue[1];
}
