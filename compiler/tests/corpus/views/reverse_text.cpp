#include <algorithm>
#include <iterator>
#include <span>
#include <string_view>
#include <type_traits>

constexpr int tail() {
    std::string_view key = "team:unit:hp";
    auto colon = std::find(key.rbegin(), key.rend(), ':');
    auto field = key.substr(colon.base() - key.begin());
    if (field != "hp") return -1;
    if (*std::crbegin(field) != 'p' || field.crbegin()[1] != 'h') return -2;
    return field.crend() - field.crbegin();
}
static_assert(tail() == 2);

int main() {
    char buffer[] = {'a', 'b', 'c', 'd'};
    const std::span<char> writable(buffer);
    *writable.subspan(1, 2).rbegin() = 'g';
    std::span<const char> text = writable;
    auto it = std::rbegin(text);
    static_assert(std::is_same_v<decltype(*it), const char&>);
    return 100 * tail() + 10 * (*it - 'a') + (it[1] - 'a');
}
