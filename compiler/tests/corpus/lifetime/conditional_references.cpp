int live, destroyed;

struct Token {
    int value;
    Token(int n) : value(n) { ++live; }
    Token(const Token&) = delete;
    const int& get() const { return value; }
    ~Token() {
        --live;
        ++destroyed;
    }
};

struct View {
    const int& item;
};

int main() {
    int sum = 0;
    for (int i = 0; i < 4; ++i) {
        {
            const int& x = i % 2 ? Token{3}.value : Token{4}.value;
            if (live != 1) return -1;
            sum += x;
        }
        if (live) return -2;
        {
            View view{i < 2 ? (i ? Token{2}.value : Token{1}.value) : Token{3}.value};
            if (live != 1) return -3;
            sum += view.item;
        }
        if (live) return -4;
        {
            // An indirect reference returned by a function does not extend
            // the lifetime of its receiver. Never read the dangling arm.
            const auto& choice = i % 2 ? static_cast<const int&>(Token{5}.value) : Token{6}.get();
            if (live != i % 2) return -5;
            if (i % 2) sum += choice;
        }
        if (live) return -6;
    }
    return sum + destroyed;
}
