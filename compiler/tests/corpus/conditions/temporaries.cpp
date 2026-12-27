int live = 0, seen = 0;

struct Token {
    Token() { ++live; }
    ~Token() { --live; }
    explicit operator bool() const { return live == 1; }
};

struct Gate {
    Gate(const Token&) {}
    explicit operator bool() const {
        seen += live;
        return true;
    }
};

int main() {
    if (Gate g{Token{}}) seen += live;
    while (Gate g{Token{}}) {
        seen += live;
        break;
    }
    if (const Token& t = Token{}) seen += 10 * live;
    return 10 * seen + live;
}
