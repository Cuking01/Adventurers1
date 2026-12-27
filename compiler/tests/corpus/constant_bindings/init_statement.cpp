#include <utility>
constexpr int cast(int mana) {
    if (auto [limit, consumed] = std::make_pair(mana, 5); consumed <= limit) return limit - consumed;
    return 0;
}
static_assert(cast(3) == 0);
static_assert(cast(7) == 2);
int main() {
    return cast(12);
}
