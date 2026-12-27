namespace arena {
inline namespace stats {
struct Power {
    int n;
};
enum class Choice { small, large };
struct Units {
    enum class Scale { small, large };
};
} // namespace stats
constexpr int operator+(Power a, Power b) {
    return a.n + b.n;
}
constexpr int count(Choice c) {
    return c == Choice::large ? 4 : 1;
}
constexpr int multiplier(Units::Scale s) {
    return s == Units::Scale::large ? 2 : 1;
}
} // namespace arena
template <class T> constexpr int add(T a, T b) {
    return a + b;
}
static_assert(add(arena::Power{1}, arena::Power{3}) == 4);
static_assert(count(arena::Choice::large) == 4);
static_assert(multiplier(arena::Units::Scale::large) == 2);
int main() {
    return add(arena::Power{2}, arena::Power{5}) +
           count(arena::Choice::small) * multiplier(arena::Units::Scale::large);
}
