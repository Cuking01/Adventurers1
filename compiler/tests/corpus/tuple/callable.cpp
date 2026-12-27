#include <tuple>

struct Total {
    int n;
    int operator()(int x, int y) {
        n += x + y;
        return n;
    }
};

int main() {
    std::tuple<int, int> delta{};
    Total total{3};
    std::apply(total, delta);
    std::get<1>(delta) = 4;
    int first = std::apply(total, delta);
    std::apply(total, std::make_tuple(5, 3));
    auto sum = [](auto... items) { return (0 + ... + items); };
    return first * 100 + total.n + std::apply(sum, delta);
}
