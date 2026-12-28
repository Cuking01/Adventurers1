#include <utility>
struct Token {
    int n;
    constexpr Token(int x) : n(x) {}
    friend struct Owner;

  private:
    constexpr Token(Token&& source) : n(source.n + 2) { source.n = 0; }
    constexpr Token& operator=(Token&& source) {
        n = source.n + 3;
        source.n = 0;
        return *this;
    }
};
struct Owner {
    Token token;
};
constexpr int run() {
    Owner original{{7}};
    Owner copy = std::move(original);
    original = std::move(copy);
    return original.token.n + copy.token.n;
}
static_assert(run() == 12);
int main() {
    return run();
}
