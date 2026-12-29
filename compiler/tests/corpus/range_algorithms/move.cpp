#include <algorithm>
#include <iterator>
#include <memory>
#include <vector>
int main() {
    std::unique_ptr<int> a[3];
    for (int i = 0; i < 3; ++i) a[i] = std::make_unique<int>(i + 1);
    auto first = std::make_move_iterator(a);
    auto last = std::make_move_iterator(a + 3);
    if (std::distance(first, last) != 3 || *(2 + first) != a[2]) return -1;
    std::vector<std::unique_ptr<int>> out;
    std::copy(first, last, std::back_inserter(out));
    if (a[0] || a[1] || a[2]) return -2;
    return *out[0] + *out[2];
}
