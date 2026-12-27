#include <utility>
template <class T> constexpr auto relay(T&& value) -> decltype(auto) {
    return std::forward<T>(value);
}
constexpr int select(int& arg) {
    return arg + 1;
}
constexpr int select(int&& arg) {
    return arg - 1;
}
constexpr int run() {
    int n = 5;
    relay(n)++;
    return select(relay(n)) * 10 + select(relay(4));
}
static_assert(run() == 73);
int main() {
    return run();
}
