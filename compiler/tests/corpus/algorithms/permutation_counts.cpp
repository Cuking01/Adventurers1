#include <algorithm>
#include <functional>

int main() {
    const int a[] = {11, 22, 11, 33, 22};
    int b[] = {1, 1, 2, 2, 3};
    auto same = [](int x, int y) { return x % 10 == y % 10; };
    if (std::is_permutation(a, a + 5, b, b + 5)) return -1;
    if (!std::is_permutation(a, a + 5, b, same)) return -2;
    if (std::is_permutation(a, a + 5, b, b + 4, same)) return -3;
    b[0] = 2;
    if (std::is_permutation(a, a + 5, b, b + 5, same)) return -4;
    if (!std::is_permutation(a, a, b, b)) return -5;
    int priorities[] = {4, 4, 2, 1};
    auto end = priorities + 4;
    int count = 0;
    do {
        ++count;
    } while (std::next_permutation(priorities, end, std::greater<>{}));
    if (count != 12 || priorities[0] != 4 || priorities[3] != 1) return -6;
    if (std::prev_permutation(priorities, end, std::greater<>{})) return -7;
    return 10 * count + priorities[0];
}
