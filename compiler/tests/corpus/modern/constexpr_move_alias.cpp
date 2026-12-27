#include <utility>
constexpr int&& relay(int&& value) {
    return std::move(value);
}
constexpr int mutate() {
    int stock = 2;
    int&& alias = relay(static_cast<int&&>(stock));
    int& use = alias;
    use += 3;
    return stock * 10 + alias;
}
static_assert(relay(3) == 3);
static_assert(mutate() == 55);
int main() {
    return mutate();
}
