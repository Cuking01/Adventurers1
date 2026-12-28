#include <algorithm>

int live = 0;
int invalid = 0;
struct Token {
    int key;
    explicit Token(int k) : key(k) { ++live; }
    Token(const Token&) = delete;
    Token& operator=(const Token&) = delete;
    Token(Token&& source) : key(source.key) {
        ++live;
        source.key = -1;
    }
    Token& operator=(Token&& source) {
        if (this == &source || source.key < 0) ++invalid;
        key = source.key;
        source.key = -1;
        return *this;
    }
    ~Token() { --live; }
};

bool compare(const Token& a, const Token& b) {
    if (a.key < 0 || b.key < 0) ++invalid;
    return a.key < b.key;
}

int main() {
    int result = 0;
    {
        Token keys[] = {Token(4), Token(3), Token(1), Token(5), Token(2), Token(8), Token(9)};
        auto end = keys + 7;
        std::make_heap(keys, end - 1, compare);
        std::push_heap(keys, end, compare);
        if (keys[0].key != 9) return -1;
        std::pop_heap(keys, end, compare);
        if (end[-1].key != 9 || keys[0].key != 8) return -2;
        std::sort_heap(keys, end - 1, compare);
        for (const auto& key : keys)
            result = 10 * result + key.key;
    }
    if (live || invalid) return -3;
    return result;
}
