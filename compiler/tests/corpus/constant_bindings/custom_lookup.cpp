#include <tuple>
namespace rules {
struct Result {
    int n, unused;
    template <class T> constexpr int get() const { return -1; }
};
template <std::size_t I> constexpr int get(const Result& r) {
    return r.n + 2;
}
} // namespace rules
template <std::size_t I> constexpr int get(rules::Result&) {
    return -2;
}
namespace std {
template <> struct tuple_size<rules::Result> {
    static constexpr int value = 1;
};
template <> struct tuple_element<0, rules::Result> {
    using type = int;
};
} // namespace std
constexpr int choose(int n) {
    rules::Result result{n, 0};
    auto& [score] = result;
    ++score;
    return score * 10 + result.n;
}
static_assert(choose(4) == 74);
int main() {
    return choose(7);
}
