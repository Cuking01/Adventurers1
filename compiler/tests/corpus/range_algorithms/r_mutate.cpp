#include <algorithm>
#include <iterator>
#include <vector>
int main() {
    int a[7]{};
    int tick = 0;
    if (std::ranges::generate(a, [&] { return tick++; }) != a + 7) return -1;
    if (std::ranges::fill(a + 2, a + 4, 9) != a + 4) return -2;
    if (std::ranges::fill_n(a, -1, 3) != a) return -3;
    if (std::ranges::replace(a, 9, 3) != a + 7) return -4;
    std::ranges::replace_if(a, [](int x) { return x == 4; }, 3);
    auto tail = std::ranges::unique(a);
    if (tail.begin() != a + 5 || tail.end() != a + 7) return -5;
    auto remaining = std::ranges::remove(a, tail.begin(), 1);
    if (remaining.begin() != a + 4 || a[1] != 3) return -6;
    std::vector<int> out;
    std::ranges::generate_n(std::back_inserter(out), 3, [&] { return ++tick; });
    return a[3] + out[2];
}
