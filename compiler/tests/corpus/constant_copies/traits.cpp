#include <type_traits>

struct Seal {
    int n;
    constexpr Seal(int v) : n(v) {}
    Seal(const Seal&) = delete;
    template <class T> constexpr Seal(T& value) : n(value.n + 1) {}
};
static_assert(std::is_constructible_v<Seal, Seal&>);
static_assert(std::is_convertible_v<Seal&, Seal>);
static_assert(!std::is_copy_constructible_v<Seal>);

struct Block {
    int n;
    constexpr Block(int v) : n(v) {}
    template <class T> Block(T&) = delete;
};
static_assert(!std::is_constructible_v<Block, Block&>);
static_assert(std::is_copy_constructible_v<Block>);

struct Explicit {
    int n;
    constexpr Explicit(int x) : n(x) {}
    explicit constexpr Explicit(const Explicit&) = default;
};
static_assert(std::is_constructible_v<Explicit, const Explicit&>);
static_assert(!std::is_convertible_v<const Explicit&, Explicit>);

int main() {
    Seal source{11};
    Seal copy = source;
    return copy.n;
}
