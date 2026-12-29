#include <type_traits>

struct Watch {
    int*& current;
    constexpr operator int*&() const { return current; }
};
struct Frozen {
    int* const& current;
    constexpr operator int* const&() const { return current; }
};

constexpr int read(bool active) {
    int first = 1, second = 8, other = 13;
    int* slot = &first;
    const int* const fallback = &other;
    static_assert(std::is_same_v<decltype(active ? Watch{slot} : fallback), const int* const&>);
    static_assert(std::is_same_v<decltype(active ? fallback : Frozen{slot}), const int* const&>);
    const auto& left = active ? Watch{slot} : fallback;
    const auto& right = active ? Frozen{slot} : fallback;
    slot = &second;
    return *left + *right;
}

static_assert(read(true) == 16);
static_assert(read(false) == 26);

int main() {
    return read(true) + read(false);
}
