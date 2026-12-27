#include <array>
#include <span>

void add(std::span<int> team, int bonus) {
    for (auto& value : team) value += bonus;
}

int total(std::span<const int> team) {
    int sum = 0;
    for (int value : team) sum += value;
    return sum;
}

int main() {
    int first[] = {1, 2, 4};
    std::array<int, 3> second{3, 5, 7};
    const std::array<int, 2> other{11, 13};
    add(first, 3);
    add(second, 1);
    const std::span<int, 3> all(second);
    auto front = all.first(2);
    return total(first) + total(second) + total(other) + total(all) + total(front);
}
