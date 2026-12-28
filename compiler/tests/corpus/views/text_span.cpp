#include <algorithm>
#include <initializer_list>
#include <ranges>
#include <span>
#include <string_view>
#include <type_traits>

constexpr bool read_name() {
    std::string_view text = "spell:ice";
    std::span chars(text.substr(text.find(':') + 1));
    static_assert(std::is_same_v<decltype(chars), std::span<const char>>);
    auto word = std::string_view(chars.data(), chars.size());
    if (word != "ice" || chars[1] != 'c') return false;
    std::span tails(text.substr(text.size()));
    return tails.empty() && tails.data() == text.end();
}
static_assert(read_name());

int main() {
    std::initializer_list<int> costs{2, 4, 1};
    std::span<const int> view = costs;
    std::span blank(std::string_view{});
    if (!blank.empty() || blank.size_bytes() != 0) return -1;
    return 100 * read_name() + 10 * *std::ranges::max_element(view) + *view.rbegin();
}
