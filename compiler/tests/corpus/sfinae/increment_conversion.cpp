#include <type_traits>
#include <utility>

struct Proxy {
    int value;
    constexpr operator int&() { return value; }
};

static_assert(std::is_same_v<decltype(++std::declval<Proxy&>()), int&>);
static_assert(std::is_same_v<decltype(std::declval<Proxy&>()--), int>);
constexpr int test() {
    Proxy p{4};
    int& after = ++p;
    int before = p--;
    after += 3;
    return p.value * 10 + before;
}
static_assert(test() == 75);

int main() {
    return test();
}
