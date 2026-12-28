#include <initializer_list>

struct Source;
struct Result {
    int n;
    constexpr Result(int x) : n(x) {}
    constexpr Result(std::initializer_list<Source> items);
};
struct Source {
    int n;
    constexpr operator Result() const { return n + 10; }
};
constexpr Result::Result(std::initializer_list<Source> items) : n(items.begin()->n + 20) {}
constexpr int select(Source s) {
    Result a(s);
    Result b{s};
    Result c = {s};
    Result d = s;
    return a.n * 1000000 + b.n * 10000 + c.n * 100 + d.n;
}
static_assert(select({3}) == 13232313);
int main() {
    return select({5});
}
