#include <initializer_list>
struct Score {
    int n;
    constexpr Score() : n(1) {}
    constexpr Score(int, int) : n(2) {}
    constexpr Score(std::initializer_list<double> a) : n(3) {}
    constexpr Score(std::initializer_list<int> a) : n(*a.begin() + 4) {}
};
struct Metric {
    int n;
    template <class T>
    constexpr Metric(std::initializer_list<T> values)
        : n(static_cast<int>(values.size()) * 10 + static_cast<int>(*values.begin())) {}
};
static_assert(Score{}.n == 1);
static_assert(Score{4, 2}.n == 8);
static_assert(Score{1.0, 3.0}.n == 3);
static_assert(Metric{4, 3, 2}.n == 34);
int main() {
    Score ordinary(1, 2);
    Score direct{3, 2};
    Score copy = {2.0, 1.0};
    Metric result{9, 4, 5};
    return ordinary.n * 1000 + direct.n * 100 + copy.n * 10 + result.n;
}
