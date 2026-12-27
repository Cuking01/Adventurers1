#include <functional>
#include <utility>

struct Mode {
    int operator()(int&) & { return 1; }
    int operator()(const int&) const& { return 2; }
    int operator()(int&&) && { return 3; }
    int operator()(const int&&) const&& { return 4; }
};

struct Token {
    int value;
    explicit Token(int n) : value(n) {}
    Token(const Token&) = delete;
    Token(Token&& t) : value(t.value) { t.value = 0; }
};

int main() {
    auto bound = std::bind_front(Mode{}, 3);
    const auto& view = bound;
    int code = 1000 * bound() + 100 * view() + 10 * std::move(bound)() + std::move(view)();
    if (code != 1234) return -1;
    auto take = std::bind_front([](Token token, int extra) { return token.value + extra; }, Token(6));
    return code + std::move(take)(3);
}
