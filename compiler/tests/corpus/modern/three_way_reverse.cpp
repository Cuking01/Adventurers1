#include <compare>

struct Delta {
    int n;
    constexpr auto operator<=>(int limit) const { return n <=> limit; }
    constexpr bool operator==(int limit) const { return n == limit; }
};

struct External { int n; };
constexpr auto operator<=>(External v, int limit) { return v.n <=> limit; }
constexpr bool operator==(External v, int limit) { return v.n == limit; }

static_assert(1 < Delta{2} && 3 >= Delta{3} && 4 > Delta{3});
static_assert(8 == Delta{8} && 9 != Delta{8});
static_assert((8 <=> Delta{7}) > 0);
static_assert(3 < External{4} && 6 >= External{5});
static_assert(1 == External{1} && 2 != External{1});
static_assert((1 <=> External{2}) < 0);
int calls;
Delta read(int n) { ++calls; return {n}; }
int main() {
    if (1 >= read(3) || 3 != read(3) || (2 <=> read(2)) != 0) return 1;
    External e{6};
    if (6 > e || 1 == e || 6 != e || (4 <=> e) >= 0) return 2;
    return 39 + calls;
}
