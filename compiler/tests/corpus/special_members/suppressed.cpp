struct Token {
    int code = 4;
    Token() = default;
    Token(const Token& other) : code(other.code + 1) {}
    Token(Token&& other) : code(other.code + 2) { other.code = 0; }
};

struct Record {
    Token key;
    // Even a defaulted user-declared destructor suppresses the implicit move.
    ~Record() = default;
};

int main() {
    Record source;
    Record copy(static_cast<Record&&>(source));
    return source.key.code * 10 + copy.key.code;
}
