struct Token {
    int value;
    constexpr Token(int n) : value(n) {}

  private:
    template <class T> constexpr Token(T& source) : value(source.value + 2) {}

  public:
    constexpr int sample() {
        Token copy = *this;
        return copy.value;
    }
};

constexpr int run() {
    Token live{7};
    const Token& frozen = live;
    Token copy(frozen);
    return copy.value + live.sample();
}
static_assert(run() == 16);
int main() {
    return run();
}
