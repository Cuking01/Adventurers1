int count = 0;
struct Token {
    Token() { ++count; }
    ~Token() { --count; }
};
struct View {
    const Token& token;
};
const Token& alias(const Token& value) {
    return value;
}
int main() {
    {
        View kept{Token{}};
        View temporary(Token{});
        View passed{alias(Token{})};
        // No use of either dangling reference.
        if (count != 1) return -1;
    }
    return count;
}
