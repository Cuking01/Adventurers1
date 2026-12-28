#include "native_noexcept.hpp"
#include <expected>
#include <utility>

int released;
struct Token {
    int id;
    explicit Token(int code) NATIVE_NOEXCEPT : id(code) {}
    Token(const Token&) = delete;
    Token& operator=(const Token&) = delete;
    Token(Token&& other) NATIVE_NOEXCEPT : id(other.id) { other.id = 0; }
    Token& operator=(Token&& other) NATIVE_NOEXCEPT {
        released += id;
        id = other.id;
        other.id = 0;
        return *this;
    }
    ~Token() { released += id; }
};

int main() {
    {
        using Result = std::expected<Token, Token>;
        Result first(std::in_place, 8);
        Result second(std::unexpect, 3);
        Result owner(std::move(first));
        if (!first || first->id || owner->id != 8) return -1;
        first = std::move(second);
        if (first || second || first.error().id != 3 || second.error().id) return -2;
        first = std::move(owner);
        if (!first || first->id != 8 || owner->id || released != 3) return -3;
        first = Token(7);
        if (first->id != 7 || released != 11) return -4;
        first = std::unexpected<Token>(std::in_place, 5);
        if (first || first.error().id != 5 || released != 18) return -5;
    }
    return released;
}
