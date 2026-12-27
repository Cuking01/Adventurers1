using Rule = int (*)(int);
template <int N> constexpr Rule bonus() {
    return [](int value) { return value + N; };
}
constexpr Rule twice = bonus<2>();
static_assert(twice(2) == 4);
int main() {
    Rule f = bonus<5>();
    return f(twice(3));
}
