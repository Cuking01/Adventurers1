#include <array>
#include <initializer_list>
#include <iterator>
#include <span>
#include <string_view>
constexpr int run() {
    int v[3] = {1, 2, 3};
    const int c[2] = {4, 8};
    std::initializer_list<int> l{2, 4};
    const std::initializer_list<int> k{6, 9};
    if (std::empty(v) || std::empty(c) || std::empty(l) || std::empty(k)) return -1;
    if (std::begin(v) != v || std::cbegin(c) != c) return -2;
    if (*std::begin(l) != 2 || *std::cbegin(l) != 2 || *std::begin(k) != 6 || *std::data(l) != 2) return -3;
    if (std::end(k) - std::begin(k) != 2 || std::size(l) != 2) return -4;
    std::string_view s = "two";
    if (std::empty(s) || std::cbegin(s) != s.data() || std::data(s) != s.data() || std::size(s) != 3)
        return -5;
    const std::span<int> all(v);
    *std::begin(all) = 4;
    std::array<int, 0> none{};
    if (!std::empty(none) || std::cbegin(none) != std::end(none)) return -6;
    return 100 * v[0] + 10 * std::size(c) + std::size(v);
}
static_assert(run() == 423);
int main() {
    return run();
}
