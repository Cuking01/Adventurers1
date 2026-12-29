// A better conversion wins before a preference for the spelling of the operator.
struct Score {
    int n;
    constexpr bool operator==(int other) const { return n == other; }
    constexpr int operator<=>(int other) const { return n - other; }
};

constexpr bool operator==(double, Score) { return false; }
constexpr bool operator!=(Score, double) { return true; }
constexpr bool operator<(Score, double) { return false; }
constexpr bool operator>(double, Score) { return false; }

// With equal conversions prefer the exact operator, then a forward rewrite.
struct Tie {
    int n;
    constexpr bool operator==(int) const { return true; }
    constexpr int operator<=>(int) const { return -1; }
};
constexpr bool operator==(int, Tie) { return false; }
constexpr bool operator<(Tie, int) { return false; }
constexpr int operator<=>(int, Tie) { return -1; }

// The free pointer overload is more specialized, even when rewritten.
struct Pattern {
    template<class T> constexpr bool operator==(T) const { return false; }
};
template<class T> constexpr bool operator==(T*, Pattern) { return true; }
constexpr bool specialized() {
    int* p = nullptr;
    return Pattern{} == p && p == Pattern{};
}
static_assert(specialized());

constexpr int check(int n) {
    Score x{n};
    if (!(n == x) || x != n || !(x < n + 1) || !(n + 1 > x)) return 1;
    if (double(n) == x || !(x != double(n)) || x < double(n + 1)) return 2;
    Tie t{n};
    if (n == t || !(t == n) || !(n != t) || t != n) return 3;
    if (t < n || !(n < t) || !(t <= n)) return 4;
    if (!specialized()) return 5;
    return 42;
}
static_assert(check(3) == 42);
int main() { return check(7); }
