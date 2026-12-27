struct Sample {
    int n;
    constexpr operator int() { return ++n; }
};
constexpr int count() {
    Sample s{3};
    static_assert(sizeof(Sample{}) == sizeof(Sample));
    int amount = sizeof(+s) == sizeof(int) ? 10 : 20;
    return amount + s.n;
}
static_assert(count() == 13);
int main() {
    return count();
}
