#include <algorithm>

int main() {
    const char moves[] = "WABABA";
    const char combo[] = "ABA";
    const char longer[] = "WABABAA";
    const char* end = moves + 6;
    auto first = std::search(moves, end, combo, combo + 3);
    auto last = std::find_end(moves, end, combo, combo + 3);
    if (first != moves + 1 || last != moves + 3) return -1; // Overlapping matches.
    if (std::find_end(moves, end - 1, combo, combo + 3) != first) return -2;
    if (std::search(moves, end, combo, combo) != moves) return -3;
    if (std::find_end(moves, end, combo, combo) != end) return -4;
    if (std::search(moves, end, longer, longer + 7) != end) return -5;
    if (std::find_end(end, end, combo, combo + 3) != end) return -6;
    if (std::find_first_of(moves, end, combo, combo) != end) return -7;
    if (std::find_first_of(moves, end, combo + 1, combo + 2) != moves + 2) return -8;
    return 10 * (first - moves) + (last - moves);
}
