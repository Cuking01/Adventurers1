#include <type_traits>
struct Token {
    Token() = default;
    Token(const Token&) = delete;
    Token(Token&&) = delete;
};
struct Factory {
    Token operator()() const;
};
struct Source {
    int& operator()();
};
struct Explicit {
    explicit Explicit(int);
};
int compute(double);

static_assert(std::is_invocable_r_v<Token, Factory>);
static_assert(!std::is_invocable_r_v<Token&, Factory>);
static_assert(std::is_invocable_r_v<int&, Source>);
static_assert(!std::is_invocable_r_v<int*, Source>);
static_assert(!std::is_invocable_r_v<Explicit, Source>);
static_assert(!std::is_invocable_v<decltype(compute), void>);
static_assert(!std::is_invocable_v<decltype(compute), void*>);
static_assert(!std::is_invocable_v<void*>);
static_assert(!std::is_invocable_v<int[]>);
static_assert(!std::is_invocable_v<int[4]>);
int main() {
    return std::is_invocable_r_v<void, Factory> ? 3 : 1;
}
