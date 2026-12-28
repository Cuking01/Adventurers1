#include <utility>
struct CopyOnly {
    int n;
    constexpr CopyOnly(int x) : n(x) {}
    constexpr CopyOnly(const CopyOnly& x) : n(x.n + 1) {}
};
struct Token {
    int n;
    constexpr Token(int x) : n(x) {}
    constexpr Token(const Token& x) : n(x.n + 3) {}
    constexpr Token(Token&& x) : n(x.n + 5) { x.n = 0; }
};
struct Badge {
    CopyOnly label;
    Token token;
};
constexpr int score() {
    Badge a{4, 3};
    Badge b(std::move(a));
    return b.label.n * 100 + b.token.n * 10 + a.token.n;
}
static_assert(score() == 580);
int main() {
    return score();
}
