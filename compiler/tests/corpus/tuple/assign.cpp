#include <tuple>
#include <utility>

struct Token {
    int n;
    explicit Token(int value) : n(value) {}
    Token(const Token&) = delete;
    Token(Token&& source) : n(source.n) { source.n = 0; }
    Token& operator=(Token&& source) {
        n = source.n;
        source.n = 0;
        return *this;
    }
};

int main() {
    auto first = std::make_tuple(Token(7), Token(2));
    auto second = std::make_tuple(Token(0), Token(0));
    second = std::move(first);
    return std::get<0>(second).n * 10 + std::get<1>(second).n +
           std::get<0>(first).n + std::get<1>(first).n;
}
