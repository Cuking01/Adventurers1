#include <type_traits>

struct Item {
    int n;
    constexpr Item(int x) : n(x) {}
};

struct Named {
    int n;
    explicit constexpr Named(int x) : n(x) {}
};

static_assert(std::is_assignable_v<Item&, int>);
static_assert(!std::is_assignable_v<Named&, int>);
static_assert(!std::is_assignable_v<const Item&, int>);

constexpr int rank(const Item&) {
    return 1;
}
constexpr int rank(Item&&) {
    return 2;
}

static_assert(rank(3) == 2);
int main() {
    Item item{1};
    item = 7;
    return item.n + rank(4);
}
