#include <expected>
#include <utility>

struct Rank {
    int operator()(int&) const { return 1; }
    int operator()(const int&) const { return 2; }
    int operator()(int&&) const { return 3; }
    int operator()(const int&&) const { return 4; }
};

int main() {
    using R = std::expected<int, int>;
    R a(4), b(std::unexpect, 5);
    const auto& x = a;
    const auto& y = b;
    auto inspect = [](auto&& n) { return R(Rank{}(std::forward<decltype(n)>(n))); };
    int v = *a.transform(Rank{}) * 1000 + *x.transform(Rank{}) * 100 + *std::move(a).transform(Rank{}) * 10 +
            *std::move(x).transform(Rank{});
    int e = b.transform_error(Rank{}).error() * 1000 + y.transform_error(Rank{}).error() * 100 +
            std::move(b).transform_error(Rank{}).error() * 10 + std::move(y).transform_error(Rank{}).error();
    int ok = *a.and_then(inspect) * 1000 + *x.and_then(inspect) * 100 + *std::move(a).and_then(inspect) * 10 +
             *std::move(x).and_then(inspect);
    int recovery = *b.or_else(inspect) * 1000 + *y.or_else(inspect) * 100 +
                   *std::move(b).or_else(inspect) * 10 + *std::move(y).or_else(inspect);
    if (v != 1234 || v != e || v != ok || v != recovery) return -1;
    return v;
}
