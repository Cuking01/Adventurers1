#include <initializer_list>
constexpr int select(std::initializer_list<int>) {
    return 1;
}
constexpr int select(std::initializer_list<double>) {
    return 2;
}
constexpr int prefer(int) {
    return 3;
}
constexpr int prefer(int (&&)[2]) {
    return 4;
}
constexpr int prefer(std::initializer_list<double>) {
    return 5;
}
template <class T> constexpr int scalarOrList(T) {
    return 6;
}
template <class T> constexpr int scalarOrList(std::initializer_list<T>) {
    return 7;
}
template <class T> constexpr int numeric(std::initializer_list<T> list) {
    return static_cast<int>(*list.begin() + list.begin()[1]);
}
static_assert(select({1, 2}) == 1);
static_assert(select({1.0, 2.0}) == 2);
static_assert(prefer({3}) == 5);
static_assert(prefer({1, 2}) == 5);
static_assert(scalarOrList({4, 5}) == 7);
static_assert(numeric<double>({4, 5.5}) == 9);
int main() {
    return select({2, 3}) * 10000 + select({1.0, 2.0}) * 1000 + prefer({1, 2}) * 100 +
           scalarOrList({4, 5}) * 10 + numeric<double>({3, 4.5});
}
