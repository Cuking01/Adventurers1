#include <algorithm>

template <class T> struct Value {
    T score;
    constexpr bool operator<(const Value& other) const { return score < other.score; }
};

template <class T> constexpr T higher(const Value<T>& a, const Value<T>& b) {
    return std::max(a, b).score;
}

constexpr Value<int> a{2}, b{4};
constexpr Value<double> c{3.25}, d{1.5};
static_assert(a < b);
static_assert(higher(a, b) == 4 && higher(c, d) == 3.25);
int main() {
    return higher(a, b) + int(4 * higher(c, d));
}
