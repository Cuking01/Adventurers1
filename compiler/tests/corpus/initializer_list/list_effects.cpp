#include <initializer_list>
template <class T> constexpr int digits(const std::initializer_list<T>& values) {
    int n = 0;
    for (auto i : values)
        n = n * 10 + i;
    return n;
}
template <class T> constexpr int withDefault(std::initializer_list<T> values, T fallback) {
    return values.size() ? *values.begin() : fallback;
}
template <class T> constexpr int add(T a, T b) {
    return a + b;
}
constexpr int run(int n) {
    int a = digits({++n, ++n, ++n});
    if (a % 10 != n) return -1;
    auto list = {++n, ++n};
    auto copy = list;
    return a * 100 + digits(copy);
}
static_assert(run(0) == 12345);
static_assert(withDefault({}, 5) == 5);
static_assert(digits<int>({}) == 0);
static_assert(add({4}, 6) == 10);
int main() {
    return run(2) + withDefault({}, 9) + digits<int>({}) + add({3}, 5);
}
