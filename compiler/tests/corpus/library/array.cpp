#include <algorithm>
#include <array>

int main() {
    std::array<int, 4> damage{4, 1, 35, 9};
    int sum = 0;
    for (int x : damage) sum += std::clamp(x, 2, 10);
    auto smallest = std::min_element(damage.begin(), damage.end());
    return sum * 100 + *smallest;
}
