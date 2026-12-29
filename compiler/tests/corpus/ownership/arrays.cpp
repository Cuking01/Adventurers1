#include <memory>
#include <type_traits>
#include <utility>
struct Base { int n; };
struct Child : Base { int m; };
static_assert(!std::is_constructible_v<std::unique_ptr<Base[]>, Child*>);
int live;
struct Item {
    Item() { ++live; }
    ~Item() { --live; }
};
int main() {
    auto xs = std::make_unique<int[]>(8);
    if (xs[2] != 0) return -1;
    for (int i = 0; i < 8; ++i) xs[i] = i * i;
    std::unique_ptr<const int[]> ys(std::move(xs));
    if (xs || !ys) return -2;
    {
        std::unique_ptr<Item[]> mine(new Item[4]);
        auto yours = std::make_unique<Item[]>(3);
        mine = std::move(yours);
        if (live != 3) return -3;
        mine.reset();
        if (live) return -4;
    }
    return ys[7] - ys[2];
}
