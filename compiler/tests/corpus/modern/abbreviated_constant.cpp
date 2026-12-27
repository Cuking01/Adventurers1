constexpr auto greater(auto a, auto b) {
    return a < b ? b : a;
}
constexpr int twice(auto f, auto x) {
    return f(x) + f(x);
}
static_assert(greater(5, 8) == 8);
int main() {
    return twice([](auto n) { return n + 1; }, greater(3.25, 7));
}
