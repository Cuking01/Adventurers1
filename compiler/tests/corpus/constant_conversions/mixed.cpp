struct Score {
    int n;
    constexpr Score(int x) : n(x) {}
};
struct Read {
    int n;
    int* reads;
    constexpr operator int() const {
        ++*reads;
        return n;
    }
};
struct Adjust {
    int n;
    constexpr operator int&() { return n; }
};
struct Weight {
    double n;
    constexpr operator double() const { return n; }
};
constexpr int test(bool take) {
    int reads = 0, fallback = 2;
    Score current(11);
    Score a = take ? current : fallback;
    Score b = take ? 4 : current;
    Read source{7, &reads};
    int c = take ? source : fallback;
    int d = take ? fallback : source;
    double mixed = take ? Weight{3.5} : source;
    int truncated = take ? Weight{3.5} : 8;
    Adjust handle{5};
    (take ? handle : fallback) += 3;
    (take ? fallback : handle) *= 2;
    return (a.n + b.n) * 100000 + reads * 10000 + (c + d) * 1000 + static_cast<int>(mixed * 2) * 100 +
           truncated * 10 + handle.n + fallback;
}
static_assert(test(true) == 1519742);
static_assert(test(false) == 1330495);
int main() {
    return test(true) + test(false);
}
