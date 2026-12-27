#include <tuple>
constexpr int& select(int& hp, int& mp) {
    auto [x, y] = std::tie(hp, mp);
    return x < y ? x : y;
}
constexpr int adjust(int hp, int mp) {
    select(hp, mp) += 4;
    return hp * 10 + mp;
}
static_assert(adjust(2, 5) == 65);
int main() {
    return adjust(4, 3);
}
