#include <array>
#include <cstddef>

template <template <class, std::size_t> class Buffer, class Value, std::size_t N>
constexpr int total(const Buffer<Value, N>& values) {
    int score = 0;
    for (std::size_t i = 0; i < N; ++i)
        score += values[i];
    return score;
}
template <template <class, std::size_t> class Buffer> struct Round {
    Buffer<int, 3> rolls;
};
constexpr Round<std::array> roundData{{{3, 2, 4}}};
static_assert(total(roundData.rolls) == 9);
int main() {
    return total(roundData.rolls);
}
