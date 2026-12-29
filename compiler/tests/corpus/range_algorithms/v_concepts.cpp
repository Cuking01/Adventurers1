#include <ranges>
#include <span>
#include <vector>
#include <deque>
#include <type_traits>

int main() {
    static_assert(std::ranges::range<int[3]>);
    static_assert(!std::ranges::range<int>);
    static_assert(std::ranges::input_range<std::span<const int>>);
    static_assert(std::ranges::output_range<int[3], int>);
    static_assert(!std::ranges::output_range<const int[3], int>);
    static_assert(std::ranges::contiguous_range<std::vector<int>>);
    static_assert(!std::ranges::contiguous_range<std::deque<int>>);
    static_assert(std::ranges::random_access_range<std::deque<int>>);
    static_assert(std::ranges::borrowed_range<std::span<int>>);
    static_assert(!std::ranges::borrowed_range<std::vector<int>>);
    static_assert(!std::ranges::viewable_range<std::initializer_list<int>>);
    int a[] = {1, 2};
    auto ref = std::views::all(a);
    static_assert(std::ranges::view<decltype(ref)>);
    static_assert(std::ranges::borrowed_range<decltype(ref)>);
    static_assert(std::ranges::common_range<decltype(ref)>);
    auto odd = ref | std::views::filter([](int n) { return n % 2 == 1; });
    static_assert(std::ranges::bidirectional_range<decltype(odd)>);
    static_assert(!std::ranges::sized_range<decltype(odd)>);
    static_assert(!std::ranges::borrowed_range<decltype(odd)>);
    return *odd.begin();
}
