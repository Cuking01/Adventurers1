#include <type_traits>

struct Pair { int x, y; };

int calls;
struct Range {
    Pair values[2];
    Pair* begin() { ++calls; return values; }
    Pair* end() { return values + 2; }
};

auto fact(int n) {
    if (!n) return 1;
    return n * fact(n - 1);
}

int main() {
    using Array = int[3];
    auto first = [](Array& a) {
        for (auto& n : a) if (n) return n;
        return 0;
    };
    auto sum = [](Pair p) {
        auto [x, y] = p;
        return x + y;
    };
    auto find = [](Range& range) {
        for (auto& [x, y] : range) if (x) return x + y;
        return 0;
    };
    auto next = [i = 0]() mutable { return ++i; };
    static_assert(std::is_same_v<std::invoke_result_t<decltype(first), Array&>, int>);
    static_assert(std::is_same_v<std::invoke_result_t<decltype(sum), Pair>, int>);
    static_assert(std::is_same_v<std::invoke_result_t<decltype(find), Range&>, int>);
    static_assert(!std::is_invocable_v<const decltype(next)&>);
    static_assert(std::is_invocable_v<decltype(next)&>);
    static_assert(std::is_same_v<decltype(fact(7)), int>);
    if (calls) return 1;
    Array a{0, 4, 5};
    Range r{{{0, 0}, {2, 4}}};
    return first(a) + sum(r.values[1]) + find(r) + next() + fact(4) + calls;
}
