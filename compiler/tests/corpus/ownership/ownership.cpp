#include <memory>
#include <utility>
#include <type_traits>
int live;
struct Item {
    int n;
    Item() : n(1) { ++live; }
    Item(int a, int b) : n(a + b) { ++live; }
    ~Item() { --live; }
};
static_assert(!std::is_copy_constructible_v<std::unique_ptr<Item>>);
static_assert(std::is_move_constructible_v<std::unique_ptr<Item>>);
#ifdef __ADVCC__
static_assert(sizeof(std::unique_ptr<Item>) == sizeof(Item*));
#endif

int main() {
    int n = 0;
    {
        auto a = std::make_unique<Item>(10, 12);
        auto b = std::move(a);
        if (a || b == nullptr || live != 1) return -1;
        std::unique_ptr<Item> c;
        c.reset(new Item());
        c = std::move(b);
        if (b || c->n != 22 || live != 1) return -2;
        auto p = c.release();
        if (c.get() || p->n != 22 || live != 1) return -3;
        b.reset(p);
        a = std::make_unique<Item>(12, 8);
        a.swap(b);
        n = a->n + (*b).n;
        b = nullptr;
        if (live != 1) return -4;
    }
    return live == 0 ? n : -5;
}
