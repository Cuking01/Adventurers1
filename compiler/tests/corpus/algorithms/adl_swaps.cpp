#include <algorithm>

namespace game {
struct Token {
    int value;
    Token(int n) : value(n) {}
    Token(const Token&) = delete;
    Token& operator=(const Token&) = delete;
};

int changes;
void swap(Token& x, Token& y) {
    int n = x.value;
    x.value = y.value;
    y.value = n;
    ++changes;
}
bool operator<(const Token& a, const Token& b) { return a.value < b.value; }
} // namespace game

int main() {
    game::Token a[]{1, 2, 3, 4};
    game::Token b[]{5, 6};
    std::reverse(a, a + 4);
    if (game::changes != 2 || a[0].value != 4 || a[3].value != 1) return -1;
    if (std::swap_ranges(a, a + 2, b) != b + 2 || game::changes != 4) return -2;
    if (!std::next_permutation(a, a + 4)) return -3;
    if (a[0].value != 6 || a[1].value != 1 || a[2].value != 2 || a[3].value != 5) return -4;
    auto mid = std::partition(a, a + 4, [](const game::Token& t) { return t.value < 3; });
    if (mid - a != 2 || a[0].value + a[1].value != 3) return -5;
    return b[0].value * 10 + b[1].value;
}
