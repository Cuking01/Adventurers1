#include <iterator>
#include <type_traits>
#include <deque>
#include <set>
#include <unordered_set>
int main() {
    using CI = const int*;
    static_assert(std::is_same_v<std::iter_value_t<CI>, int>);
    static_assert(std::is_same_v<std::iter_reference_t<CI>, const int&>);
    static_assert(std::is_same_v<std::iter_rvalue_reference_t<CI>, const int&&>);
    using R = std::iterator_traits<std::deque<int>::iterator>;
    static_assert(std::is_same_v<R::iterator_category, std::random_access_iterator_tag>);
    using B = std::iterator_traits<std::set<int>::iterator>;
    static_assert(std::is_same_v<B::iterator_category, std::bidirectional_iterator_tag>);
    using F = std::iterator_traits<std::unordered_set<int>::iterator>;
    static_assert(std::is_same_v<F::iterator_category, std::forward_iterator_tag>);
    int a[] = {3, 7};
    std::ranges::iter_swap(a + 0, a + 1);
    return std::ranges::iter_move(a + 0);
}
