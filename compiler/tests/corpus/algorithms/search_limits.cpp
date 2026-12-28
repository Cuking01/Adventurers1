#include <algorithm>

int main() {
    int text[] = {4, 4, 4, 4};
    int pattern[] = {4, 4, 4, 9};
    int calls = 0;
    auto same = [&calls](int a, int b) {
        ++calls;
        return a == b;
    };
    // Exactly one starting position can accommodate the full pattern.
    if (std::find_end(text, text + 4, pattern, pattern + 4, same) != text + 4) return -1;
    if (calls > 4) return -2;
    calls = 0;
    if (std::search_n(text, text + 4, 4, 4, same) != text) return -3;
    if (calls > 4) return -4;
    calls = 0;
    if (std::adjacent_find(pattern + 2, pattern + 4, same) != pattern + 4) return -5;
    return calls;
}
