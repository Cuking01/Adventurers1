#include <type_traits>
struct Small {
    unsigned x : 7;
    unsigned y : 5;
};
constexpr Small k{4, 7};
static_assert(k.x - k.y < 0);
static_assert(std::is_same_v<decltype(+k.x), int>);
static_assert(std::is_same_v<decltype(Small::x), unsigned>);
static_assert(std::is_same_v<decltype((k.x)), const unsigned&>);
constexpr int verify() {
    Small s{2, 3};
    if (-s.x >= 0 || s.x - s.y >= 0 || s.y + -4 >= 0) return -10;
    auto copy = s.x;
    static_assert(std::is_same_v<decltype(copy), unsigned>);
    return (s.x ? s.y : -1) - 4;
}
static_assert(verify() == -1);
int main() {
    Small s{4, 7};
    if (s.x - s.y >= 0 || -s.x >= 0) return 0;
    return verify() + 43;
}
