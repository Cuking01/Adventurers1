int live = 0, constructed = 0;
struct Token {
    int value;
    Token(int v) : value(v) {
        ++live;
        ++constructed;
    }
    Token(const Token&) = delete;
    Token(Token&&) = delete;
    ~Token() { --live; }
};

Token make(int n) {
    return Token{n};
}
auto reader(int n) {
    return [read = [token = make(n)] { return token.value; }] { return read() + live; };
}
int main() {
    int result = 0;
    {
        auto f = reader(5);
        auto g = [token = Token{7}] { return token.value; };
        result = 100 * f() + 10 * g() + constructed;
    }
    return result + 1000 * live;
}
