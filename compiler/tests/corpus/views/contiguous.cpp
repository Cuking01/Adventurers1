#include <iterator>
#include <ranges>
#include <span>
#include <string_view>
#include <type_traits>

struct Frame {
    int hp[3];
    constexpr int* begin() { return hp; }
    constexpr int* end() { return hp + 3; }
    constexpr const int* begin() const { return hp; }
    constexpr const int* end() const { return hp + 3; }
    constexpr std::size_t size() const { return 3; }
};

using Mutable = std::span<int>;
using Read = std::span<const int>;
using Fixed = std::span<int, 3>;
using Slice = std::ranges::subrange<int*, const int*>;
using Reversed = std::ranges::subrange<std::reverse_iterator<int*>>;

static_assert(std::is_convertible_v<Frame&, Mutable>);
static_assert(!std::is_constructible_v<Mutable, Frame>);
static_assert(std::is_constructible_v<Read, Frame>);
static_assert(!std::is_constructible_v<Mutable, const Frame&>);
static_assert(std::is_constructible_v<Read, const Frame&>);
static_assert(std::is_constructible_v<Fixed, Frame&>);
static_assert(!std::is_convertible_v<Frame&, Fixed>);
static_assert(std::is_constructible_v<Mutable, Slice>);
static_assert(!std::is_constructible_v<Mutable, Reversed>);
static_assert(!std::is_constructible_v<Read, Reversed>);
static_assert(std::is_convertible_v<std::string_view, std::span<const char>>);
static_assert(!std::is_constructible_v<std::span<char>, std::string_view>);

int main() {
    Frame hp{{3, 4, 7}};
    std::span first(hp);
    auto last = hp.hp + 3;
    const int* stop = last;
    std::span view = Slice{hp.hp + 1, stop};
    std::span mixed(hp.hp, stop);
    static_assert(std::is_same_v<decltype(mixed), std::span<int>>);
    if (mixed.data() != first.data() || mixed.size() != first.size()) return -1;
    std::span<const int> read = hp;
    first.front() += 3;
    view.front() += 4;
    Fixed t(hp);
    return 100 * read[0] + 10 * view[0] + t.back();
}
