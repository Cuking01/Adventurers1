#include <algorithm>
struct Unit { int rank, id; };

int main() {
    Unit seq[] = {{7,1}, {5,2}, {5,3}, {2,4}, {7,5}, {5,6}, {4,7}};
    int expected[] = {1, 5, 2, 3, 6, 7, 4};
    if (std::ranges::inplace_merge(seq, seq + 4, std::ranges::greater{}, &Unit::rank) != seq + 7) return -1;
    if (!std::ranges::equal(seq, expected, {}, &Unit::id)) return -2;
    auto end = std::ranges::inplace_merge(seq, seq, seq + 7, std::ranges::greater{}, &Unit::rank);
    return end == seq + 7 ? seq[0].rank + seq[6].rank : -3;
}
