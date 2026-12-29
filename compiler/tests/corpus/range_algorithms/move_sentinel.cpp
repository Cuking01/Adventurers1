#include <iterator>
#include <type_traits>
#include <utility>

int main() {
    int values[] = {10, 12, 20};
    auto first = std::make_move_iterator(values);
    std::move_sentinel<int*> last(values + 3);
    std::move_sentinel<const int*> end(last);
    std::move_sentinel<const int*> assigned;
    assigned = last;
    if (assigned.base() != values + 3) return -4;
    if (end - first != 3 || first - last != -3) return -1;
    if (first == end || !(last != first)) return -2;
    int sum = 0;
    for (; first != last; ++first) sum += *first;
    if (!(last == first) || first != end) return -3;
    static_assert(std::is_same_v<decltype(first.base()), int* const&>);
    static_assert(std::is_same_v<decltype(std::move(first).base()), int*>);
    return sum;
}
