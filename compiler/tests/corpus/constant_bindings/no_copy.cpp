struct Token {
    int id;
    int power;
    constexpr Token(int id, int n) : id(id), power(n) {}
    Token(const Token&) = delete;
    Token(Token&&) = delete;
};
constexpr int run(int n) {
    auto [id, cost] = Token{3, n};
    const auto& [slot, bonus] = Token{2, n + 1};
    return id * cost + slot * bonus;
}
static_assert(run(4) == 22);
int main() {
    return run(5);
}
