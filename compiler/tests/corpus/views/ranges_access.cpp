#include <array>
#include <iterator>
#include <ranges>
#include <span>
#include <string_view>
#include <type_traits>

using Team = std::array<int, 4>;
using Writable = std::span<int>;
using Reverse = std::ranges::subrange<std::reverse_iterator<const int*>>;
static_assert(std::is_same_v<std::ranges::range_reference_t<const Writable>, int&>);
static_assert(std::is_same_v<std::ranges::range_reference_t<const Team>, const int&>);
static_assert(std::is_same_v<std::ranges::range_value_t<std::string_view>, char>);
static_assert(std::is_same_v<std::ranges::range_size_t<Team>, std::size_t>);
static_assert(std::is_same_v<std::ranges::range_difference_t<Team>, std::ptrdiff_t>);
static_assert(std::is_same_v<std::ranges::range_reference_t<Reverse>, const int&>);
static_assert(std::is_same_v<std::ranges::range_value_t<Reverse>, int>);

int main() {
    int raw[]{3, 5, 7};
    const Writable view(raw);
    auto pos = std::ranges::rbegin(view);
    *pos = 8;
    auto read = std::ranges::cdata(raw);
    static_assert(std::is_same_v<decltype(read), const int*>);
    auto tail = std::ranges::data(Writable{raw}.subspan(1));
    tail[0] += 2;
    auto letter = std::ranges::crbegin(std::string_view("abc"));
    if (*letter != 'c') return -1;
    const Team costs{2, 4, 8, 9};
    auto last = std::ranges::cend(costs);
    auto first = std::ranges::cbegin(costs);
    return 1000 * read[2] + 100 * *tail + 10 * (last - first) + std::ranges::ssize(raw);
}
