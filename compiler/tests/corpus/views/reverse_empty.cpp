#include <algorithm>
#include <array>
#include <initializer_list>
#include <iterator>
#include <span>
#include <string_view>

struct Entry {
    Entry() = delete;
};

constexpr bool check() {
    std::array<Entry, 0> empty{};
    if (empty.rbegin() != empty.rend() || std::crbegin(empty) != empty.crend()) return false;
    std::span<const int> window;
    if (std::rbegin(window).base() != window.end()) return false;
    if (std::find(window.rbegin(), window.rend(), 2) != window.rend()) return false;
    if (std::distance(window.rbegin(), window.rend()) != 0) return false;
    std::string_view text;
    if (text.rbegin() + 0 != text.rend() || text.crend() - text.crbegin() != 0) return false;
    std::initializer_list<int> values{};
    auto start = std::rbegin(values);
    return start == std::rend(values) && std::next(start, 0) == start;
}
static_assert(check());
int main() {
    return check();
}
