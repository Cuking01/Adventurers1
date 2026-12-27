constexpr int range(int n) {
    int result = 0;
    for (int i = 0; i < n; ++i) {
        auto step = [i](auto value) { return value * 2 + i; };
        result = step(result);
    }
    return result;
}
static_assert(range(4) == 11);
static_assert(range(5) == 26);
int main() {
    return range(6);
}
