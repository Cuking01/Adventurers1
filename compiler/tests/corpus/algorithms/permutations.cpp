#include <algorithm>

int main() {
    int slots[] = {1, 2, 3};
    int source[] = {1, 2, 3};
    auto end = slots + 3;
    if (std::next_permutation(end, end) || std::prev_permutation(slots, slots + 1)) return -1;
    int codes[] = {123, 132, 213, 231, 312, 321};
    int count = 0;
    do {
        int code = slots[0] * 100 + slots[1] * 10 + slots[2];
        if (count >= 6 || code != codes[count]) return -2;
        if (!std::is_permutation(slots, end, source)) return -3;
        ++count;
    } while (std::next_permutation(slots, end));
    if (!std::equal(slots, end, source) || count != 6) return -4;
    if (std::prev_permutation(slots, end)) return -5;
    int steps = 0;
    do {
        int code = slots[0] * 100 + slots[1] * 10 + slots[2];
        if (steps >= 6 || code != codes[5 - steps]) return -6;
        ++steps;
    } while (std::prev_permutation(slots, end));
    if (slots[0] != 3 || slots[2] != 1) return -7;
    return count * 10 + steps;
}
