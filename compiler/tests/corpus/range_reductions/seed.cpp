#include <algorithm>
#include <type_traits>

struct Score {
    int n;
    Score(int x) : n(x) {}
};
struct Left {
    Score operator()(int seed, int x) const { return seed * 10 + x; }
    Score operator()(Score sum, int x) const { return sum.n + x; }
};
struct Right {
    Score operator()(int x, int seed) const { return x + seed * 10; }
    Score operator()(int x, Score sum) const { return x + sum.n; }
};

int main() {
    int values[] = {1, 2, 8};
    auto empty = std::ranges::fold_left(values, values, 4, Left{});
    auto left = std::ranges::fold_left(values, 1, Left{});
    auto right = std::ranges::fold_right(values, 1, Right{});
    static_assert(std::is_same_v<decltype(empty), Score>);
    static_assert(std::is_same_v<decltype(left), Score>);
    static_assert(std::is_same_v<decltype(right), Score>);
    if (empty.n != 4 || left.n != 21 || right.n != 21) return -1;
    return left.n + right.n;
}
