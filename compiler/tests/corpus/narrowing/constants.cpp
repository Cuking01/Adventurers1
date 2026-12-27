constexpr int offset(int n) {
    return n + 1;
}
const int reserved = 3;
constexpr unsigned max = 7;
constexpr bool next{1};
constexpr double wide{9007199254740994LL};
static_assert(wide == 0x1.0000000000001p53);
int main() {
    const int a = reserved + 1;
    const int b = a * 2;
    unsigned counts[]{a, b, offset(b), int(max), next};
    constexpr unsigned step{a + 3};
    constexpr double batch{b + 5};
    double scale{offset(b)};
    unsigned& value = counts[0];
    value += step;
    return int(value + counts[2]) + int(scale + batch);
}
