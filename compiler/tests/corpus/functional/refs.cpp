#include <functional>
#include <type_traits>

int main() {
    int first = 3, second = 7;
    std::reference_wrapper current(first);
    static_assert(std::is_same_v<decltype(current), std::reference_wrapper<int>>);
    static_assert(std::is_same_v<std::reference_wrapper<int>::type, int>);
    int& old = current;
    current = std::ref(second);
    old += 2;

    const auto alias = std::ref(current);
    alias.get() *= 2;
    auto view = std::cref(current);
    static_assert(std::is_same_v<decltype(view), std::reference_wrapper<const int>>);
    return first * 100 + second + view.get();
}
