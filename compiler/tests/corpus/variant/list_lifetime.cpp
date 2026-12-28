#include <initializer_list>
#include <variant>

int created = 0;
int destroyed = 0;

struct Token {
    int value;
    explicit Token(int n) : value(n) { ++created; }
    Token(const Token&) = delete;
    ~Token() { ++destroyed; }
};

struct Cost {
    int total = 0;
    explicit Cost(std::initializer_list<Token> tokens) {
        for (const auto& token : tokens)
            total += token.value;
        if (created - destroyed != int(tokens.size())) total = -1;
    }
};

int main() {
    std::variant<int, Cost> value(std::in_place_index<1>, {Token{1}, Token{3}});
    if (created != 2 || destroyed != 2 || std::get<Cost>(value).total != 4) return -1;
    int next = value.emplace<Cost>({Token{8}, Token{6}, Token{2}}).total;
    if (created != 5 || destroyed != 5) return -2;
    return 10 * next + destroyed;
}
