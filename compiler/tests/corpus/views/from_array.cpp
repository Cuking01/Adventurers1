#include <array>
#include <span>

int main() {
    std::array<int, 3> hp{4, 9, 16};
    std::span<int> writable(hp);
    std::span<const int, 3> read(hp);
    writable[1] += 7;

    const std::array<int, 2> limits{2, 8};
    std::span<const int> fixed(limits);
    std::array<int, 0> missing{};
    std::span<int, 0> empty(missing);
    if (!empty.empty() || empty.data() != missing.data()) return -1;
    return read[1] * 10 + fixed.back();
}
