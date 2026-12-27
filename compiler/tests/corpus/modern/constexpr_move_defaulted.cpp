#include <utility>
struct Cost {
    int n;
    constexpr Cost(int v) : n(v) {}
    Cost(const Cost&) = delete;
    constexpr Cost(Cost&&) = default;
    Cost& operator=(const Cost&) = delete;
    constexpr Cost& operator=(Cost&&) = default;
};
constexpr Cost make(int n) {
    Cost temp{n};
    return temp;
}
constexpr int go() {
    Cost a = make(5), b{2};
    Cost c(std::move(a));
    b = std::move(c);
    return b.n;
}
static_assert(go() == 5);
int main() {
    return go();
}
