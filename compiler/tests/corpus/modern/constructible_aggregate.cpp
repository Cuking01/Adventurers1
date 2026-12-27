#include <type_traits>

struct Base {
    int left;
};
struct Pair : Base {
    int right;
};
struct Item {
    int* address;
    int weight;
};
struct Locked {
    Locked() = delete;
};
struct Container {
    Locked lock;
};
struct Guard {
    explicit Guard(const Guard&);
};
static_assert(std::is_constructible_v<Pair, Base, int>);
static_assert(!std::is_constructible_v<Pair, Base, int, int>);
static_assert(std::is_constructible_v<Item, int*>);
static_assert(!std::is_constructible_v<Item, int>);
static_assert(std::is_constructible_v<int[3], int, int>);
static_assert(!std::is_constructible_v<int[2], int, int, int>);
static_assert(!std::is_default_constructible_v<Container>);
static_assert(std::is_copy_constructible_v<Guard>);
static_assert(!std::is_convertible_v<const Guard&, Guard>);
int main() {
    auto empty = [](int a) { return a + 2; };
    auto withState = [n = 2](int a) { return a + n; };
    static_assert(std::is_default_constructible_v<decltype(empty)>);
    static_assert(!std::is_default_constructible_v<decltype(withState)>);
    return withState(empty(4));
}
