template<unsigned Width>
struct Fields {
    unsigned : 3;
    int a : Width;
    unsigned : 0;
    int b : 6 = -5;
    unsigned : 1, c : 4;
    unsigned long long all : 64;
    bool operator==(const Fields&) const = default;
};
enum class Color : unsigned { black, red, blue };
struct Entry {
    Color c : 2;
    mutable unsigned visits : 8;
    int value : 8;
};
constexpr Entry entry{Color::blue, 5, -6};
static_assert(entry.value == -6 && entry.c == Color::blue);
constexpr Fields<5> f{-9, -6, 3, 1ULL << 63};
constexpr Fields<5> g{-5};
static_assert(f.a == -9 && f.b == -6 && f.c == 3 && f.all == (1ULL << 63));
static_assert(g.a == -5 && g.b == -5);
int main() {
    auto x = f;
    if (!(x == f)) return -1;
    x.b += -2;
    if (x == f || x.a != -9 || x.b != -8 || x.c != 3) return -2;
    const Entry t{Color::black, 3, -10};
    ++t.visits;
    if (t.c != Color::black || t.value != -10 || t.visits != 4) return -3;
    return 10 - x.a - x.b;
}
