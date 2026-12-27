struct Counter {
    int n;
    int* address;
    constexpr Counter(int v) : n(v), address(&n) {}
};
constexpr int sum() {
    Counter c = 3;
    Counter d = 4;
    *c.address += 7;
    *d.address += 5;
    return c.n + d.n;
}
static_assert(sum() == 19);
int main() {
    return sum();
}
