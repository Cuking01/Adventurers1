#include <utility>
struct Item {
    int cost;
};
template <class T> constexpr decltype(auto) forwardValue(T&& value) {
    return std::forward<T>(value);
}
constexpr int run() {
    Item a{1}, b{2};
    decltype(auto) x = forwardValue(a);
    decltype(auto) y = forwardValue(std::move(b));
    x.cost += 3;
    y.cost += 2;
    return a.cost * 10 + b.cost;
}
static_assert(run() == 44);
int main() {
    return run();
}
