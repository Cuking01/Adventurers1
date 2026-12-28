enum class Gate { closed, open };
constexpr int operator&&(Gate a, int b) {
    return int(a) + b;
}
constexpr int operator||(int a, Gate b) {
    return int(b) * 4 + a;
}
enum Mark { no = 0, yes = 1 };

constexpr int test() {
    int n = 0;
    if (no && ++n) return -1;
    if (!(yes || ++n)) return -2;
    int a = Gate::closed && ++n;
    int b = ++n || Gate::open;
    return a * 100 + b * 10 + n;
}
static_assert(test() == 162);
int main() {
    return test();
}
