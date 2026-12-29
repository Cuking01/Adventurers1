#include <iterator>
#include <array>

struct Equipment {
    int items[4];
};

template<class T, std::size_t N>
constexpr std::size_t length(T (&)[N]) {
    return N;
}

int run(int value) {
    int items[] = {value, 0, value + 2};
    Equipment owner{};
    std::array<int, 5> bag{};
    constexpr auto n = std::size(items);
    static_assert(n == 3);
    static_assert(length(owner.items) == 4);
    static_assert(bag.size() == 5);
    int result[n + 2]{};
    result[4] = items[2];
    return result[4];
}

int main() {
    return run(40);
}
