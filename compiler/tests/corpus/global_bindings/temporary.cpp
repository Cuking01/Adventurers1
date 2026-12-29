#include <type_traits>

int made, dropped;
struct Pair {
    int x;
    mutable int y;
    Pair(int n) : x(n), y(n + 1) { ++made; }
    ~Pair() { ++dropped; }
};
const auto& [a, b] = Pair(7);
auto&& [c, d] = Pair(10);
auto [e, f] = Pair(13);
static_assert(std::is_same_v<decltype(a), const int>);
static_assert(std::is_same_v<decltype(b), int>);
static_assert(std::is_same_v<decltype((c)), int&>);
int before = made * 10 + dropped;
int main() {
    b += d;
    c -= e;
    if (made != 3 || dropped != 0) return -1;
    return before * 100 + a + b + c + d + e + f;
}
