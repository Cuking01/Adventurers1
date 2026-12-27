#include <functional>
#include <type_traits>
#include <utility>
constexpr int add(int a, int b) {
    return a + b;
}
constexpr int sample() {
    const auto plus = std::bind_front(add, 4);
    int n = 2;
    std::identity{}(n) += 3;
    return plus(n);
}
static_assert(sample() == 9);
int main() {
    int values[] = {4, 5};
    const int n = 7;
    std::identity id;
    static_assert(std::is_same_v<decltype(id(values)), int(&)[2]>);
    static_assert(std::is_same_v<decltype(id(std::move(n))), const int&&>);
    id(values)[1] += 2;
    return id(values)[1] + sample();
}
