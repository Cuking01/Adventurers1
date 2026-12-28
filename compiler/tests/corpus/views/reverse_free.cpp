#include <initializer_list>
#include <iterator>
#include <type_traits>

int main() {
    int actions[] = {1, 2, 3, 4};
    auto first = std::rbegin(actions);
    auto last = std::rend(actions);
    if (std::crbegin(actions) != first || std::crend(actions) != last) return -1;
    std::reverse_iterator current(actions + 4);
    if (std::make_reverse_iterator(actions) != last || current != first) return -2;
    std::reverse_iterator<const int*> view = current;
    view = first + 1;
    if (*view != 3 || view.base() != actions + 3) return -3;
    std::initializer_list<int> slots{7, 1, 3};
    int code = 0;
    for (auto it = std::rbegin(slots); it != std::rend(slots); ++it)
        code = 10 * code + *it;
    return 10 * code + std::distance(first, last);
}
