#include <type_traits>

struct Base {
    int slots[3] = {4, 5, 6};
    int& result;
    constexpr explicit Base(int& n) : result(n) {}
};
struct Extra {
    int slots[2] = {1, 2};
};
struct Mid : Extra, Base {
    using Base::Base;
    using Base::slots, Base::result;
};
struct Last : Mid {
    using Mid::Mid;
};

static_assert(std::is_same_v<decltype(Mid::result), int&>);
static_assert(std::is_same_v<decltype(Last::slots), int[3]>);
static_assert(std::is_same_v<decltype((Last::slots)), int (&)[3]>);
static_assert(sizeof(Mid::slots) == 3 * sizeof(int));
static_assert(std::is_same_v<decltype(&Last::slots), int (Base::*)[3]>);

int main() {
    int n = 12;
    Last l(n);
    decltype(Last::result) r = l.result;
    r += l.slots[2];
    return n + int(sizeof(Last::slots) / sizeof(int));
}
