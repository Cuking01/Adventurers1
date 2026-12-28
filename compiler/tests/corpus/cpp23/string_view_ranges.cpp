#include <array>
#include <ranges>
#include <span>
#include <string_view>
#include <type_traits>

static_assert(std::is_constructible_v<std::string_view, std::span<const char>>);
static_assert(!std::is_convertible_v<std::span<char>, std::string_view>);
static_assert(!std::is_constructible_v<std::string_view, std::span<const int>>);

constexpr std::array<char, 3> lookup{'i', 'c', 'e'};
constexpr std::string_view global(lookup);
static_assert(global == "ice");

constexpr int read() {
    char bytes[4] = {'a', 'b', 0, 'c'};
    std::span chars(bytes);
    std::string_view first(bytes);
    std::string_view all(chars);
    if (first.size() != 2 || all.back() != 'c') return -1;
    auto part = std::string_view(std::ranges::subrange(bytes + 1, bytes + 4));
    if (part[1] != 0 || part.back() != 'c') return -2;
    std::array<char, 3> field{'z', 'n', 0};
    std::string_view token(field);
    if (token.back() != 0 || !std::string_view(chars.last(0)).empty()) return -3;
    return 100 * all.size() + 10 * part.size() + token.size();
}
static_assert(read() == 433);

struct Alias {
    const char* text;
    const char* begin() const { return text; }
    const char* end() const { return begin() + 2; }
    std::size_t size() const { return 2; }
    operator std::string_view() const { return "alias"; }
};

int main() {
    Alias name{"ab"};
    auto view = std::string_view(name);
    if (view != "alias") return -4;
    return read() + view.size() + global.size();
}
