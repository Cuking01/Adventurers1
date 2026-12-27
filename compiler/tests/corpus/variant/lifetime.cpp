#include <utility>
#include <variant>

int live = 0;
int created = 0;
int destroyed = 0;
int assigned = 0;
struct Token {
    int value;
    explicit Token(int v) : value(v) {
        ++live;
        ++created;
    }
    Token(const Token& x) : Token(x.value) {}
    Token(Token&& x) : Token(x.value) { x.value = 0; }
    Token& operator=(const Token& x) {
        value = x.value;
        ++assigned;
        return *this;
    }
    Token& operator=(Token&& x) {
        value = x.value;
        x.value = 0;
        ++assigned;
        return *this;
    }
    ~Token() {
        --live;
        ++destroyed;
    }
};

int main() {
    using Item = std::variant<std::monostate, Token>;
    {
        Item a;
        if (live || created) return -1;
        a.emplace<Token>(9);
        Item b = a;
        Item c = std::move(b);
        if (live != 3 || std::get<Token>(b).value != 0) return -2;
        b = a;
        a = std::move(c);
        if (assigned != 2 || destroyed != 0 || std::get<1>(c).value != 0) return -3;
        if (std::get<1>(b).value != 9 || std::get<1>(a).value != 9) return -4;
        a.emplace<1>(12);
        b.emplace<0>();
        c = std::monostate{};
        if (live != 1 || created != 4 || destroyed != 3) return -5;
    }
    if (live != 0 || destroyed != 4) return -6;
    return created * 100 + destroyed * 10 + assigned;
}
