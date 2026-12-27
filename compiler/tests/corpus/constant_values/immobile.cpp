struct Token {
    int value;
    constexpr Token(int n) : value(n) {}
    Token(const Token&) = delete;
    Token(Token&&) = delete;
};
constexpr Token make(int n) {
    return Token{n};
}
constexpr int read(Token t) {
    return t.value;
}
constexpr auto saved = make(4);
static_assert(read(make(3)) == 3 && saved.value == 4);
int main() {
    return read(make(8)) * 10 + saved.value;
}
