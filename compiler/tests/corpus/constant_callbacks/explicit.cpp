template <int N, class T = int> constexpr T add(T n) {
    return n + N;
}
constexpr auto pick = &add<5>;
static_assert(pick(2) == 7);
int main() {
    auto fn = add<4>;
    auto* cb = &add<3, int>;
    return pick(fn(cb(2)));
}
