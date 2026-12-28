#include <variant>

struct Tick {
    int tally;
    void operator()(bool active) { tally += active; }
    int operator()(int amount) { return tally += amount; }
};

struct Token {
    int n;
    explicit Token(int value) : n(value) {}
    Token(const Token&) = delete;
    Token(Token&&) = delete;
};

int main() {
    std::variant<int, double> amount = 3.5;
    std::variant<int, bool> count = 2;
    // Each branch converts to the requested type at the call boundary.
    auto product = [](auto x, auto y) { return x * y; };
    auto exact = std::visit<double>(product, amount, count);
    count = true;
    int rounded = std::visit<int>(product, amount, count);
    Tick tick{0};
    std::visit<void>(tick, count);
    count = 4;
    std::visit<void>(tick, count);
    auto token = std::visit<Token>([](auto x) { return Token{int(x)}; }, count);
    int bonus = std::visit<int>([] { return 2.5; });
    return int(exact) * 1000 + rounded * 100 + tick.tally * 10 + token.n + bonus;
}
