#include <new>
#include <type_traits>

int made, alive, copied, destroyed;
struct Tracked {
    int id;
    explicit Tracked(int n) : id(n) { ++made; ++alive; }
    Tracked(const Tracked& x) : id(x.id) { ++copied; ++alive; }
    ~Tracked() { ++destroyed; --alive; }
};
union Slot {
    int empty;
    Tracked item;
    Slot() : empty(0) {}
    explicit Slot(int n) : item(n) {}
    ~Slot() {}
};
static_assert(!std::is_copy_constructible_v<Slot>);
static_assert(std::is_destructible_v<Slot>);
static_assert(sizeof(Slot) == sizeof(Tracked));

struct Optional {
    Slot data;
    bool active;
    Optional() : active(false) {}
    Optional(int n) : data(n), active(true) {}
    Optional(const Optional& other) : active(other.active) {
        if (active) new (&data.item) Tracked(other.data.item);
    }
    void reset() {
        if (active) {
            data.item.~Tracked();
            data.empty = 0;
            active = false;
        }
    }
    void set(int n) {
        reset();
        new (&data.item) Tracked(n);
        active = true;
    }
    ~Optional() { reset(); }
};
int main() {
    int sum = 0;
    {
        Optional a{9};
        Optional b{a};
        Optional c;
        c.set(4);
        a.set(7);
        if (alive != 3 || copied != 1 || destroyed != 1) return 1;
        sum = a.data.item.id + b.data.item.id + c.data.item.id;
        b.reset();
        if (alive != 2 || b.data.empty != 0) return 2;
    }
    if (alive || made != 3 || copied != 1 || destroyed != 4) return 3;
    return sum * 2 + 2;
}
