int alive;
struct Token {
    int value;
    Token(int n) : value(n) { ++alive; }
    ~Token() { --alive; }
};
struct View {
    const int& value;
};

int select(bool yes) {
    static const auto& a = yes ? Token{4}.value : Token{9}.value;
    static View b{yes ? Token{6}.value : Token{3}.value};
    if (alive != 2) return -1;
    return a + b.value;
}

int main() {
    int first = select(false);
    int second = select(true);
    return first + second + alive;
}
