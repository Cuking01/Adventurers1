namespace plan {
struct Order {
    int n;
};
inline namespace v1 {
struct Token {
    int n;
};
constexpr int cost(Order order) {
    return order.n * 2;
}
} // namespace v1
inline namespace extras {
constexpr int bonus(Token token) {
    return token.n + 2;
}
} // namespace extras
constexpr int cost(Token token) {
    return token.n * 3;
}
} // namespace plan
template <class T> constexpr int inspect(T t) {
    return cost(t);
}
template <class T> constexpr int extra(T t) {
    return bonus(t);
}
static_assert(inspect(plan::Order{3}) == 6);
static_assert(inspect(plan::v1::Token{4}) == 12);
static_assert(extra(plan::Token{5}) == 7);
int main() {
    return inspect(plan::Token{5}) * 100 + extra(plan::v1::Token{1}) * 10 + inspect(plan::Order{4});
}
