#include <optional>

int made, live, destroyed, overlap;

struct Token {
    int id;
    Token() : id(3) {
        ++made;
        if (++live != 1) ++overlap;
    }
    explicit Token(int value) : id(value) {
        ++made;
        if (++live != 1) ++overlap;
    }
    ~Token() {
        --live;
        destroyed = destroyed * 10 + id;
    }
};

int main() {
    {
        std::optional<Token> empty;
        std::optional<Token> value(std::nullopt);
        if (made || live) return -1;
        auto& first = value.emplace();
        if (first.id != 3 || live != 1) return -2;
        value.emplace(5);
        if (destroyed != 3 || value->id != 5 || live != 1) return -3;
        value.reset();
        value.reset();
        if (live || destroyed != 35) return -4;
        value.emplace(7);
        value = std::nullopt;
        if (live || destroyed != 357) return -5;
        empty.emplace(9);
    }
    if (overlap || live || made != 4) return -6;
    return destroyed;
}
