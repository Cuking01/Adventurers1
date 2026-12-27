#include <initializer_list>

template <class T> using Batch = std::initializer_list<T>;

struct Base {
    template <class T> constexpr int sum(std::initializer_list<T> values) const {
        int s = 0;
        for (auto v : values)
            s += v;
        return s;
    }
};
struct Actor : Base {
    using Base::sum;
    constexpr int sum(int a) const { return -a; }
};

constexpr int run(int n) {
    const Batch<int>& weights = {n, 4, 7};
    const int(&row)[2] = {n, 6};
    auto words = {"ice", "wind"};
    auto b = std::initializer_list<int>{1, 3, 5};
    Actor a{};
    return a.sum({row[0], weights.begin()[2], b.begin()[1]}) + words.begin()[1][0] - 'a';
}
static_assert(run(3) == 35);
int main() {
    return run(7);
}
