#include <array>
#include <iterator>
#include <span>
#include <string_view>
#include <type_traits>

int main() {
    const std::array<int, 2> values{2, 3};
#if REJECT_CASE == 1
    *values.rbegin() = 7;
    return 0;
#elif REJECT_CASE == 2
    std::reverse_iterator<int*> bad = values.rbegin();
    return *bad;
#elif REJECT_CASE == 3
    std::string_view label = "ice";
    *label.rbegin() = 'x';
    return 0;
#elif REJECT_CASE == 4
    std::span<const int> view{values};
    *view.rbegin() = 8;
    return 0;
#else
    static_assert(!std::is_constructible_v<std::reverse_iterator<int*>, std::reverse_iterator<const int*>>);
    auto it = std::crbegin(values);
    static_assert(std::is_same_v<decltype(*it), const int&>);
    return *it;
#endif
}
