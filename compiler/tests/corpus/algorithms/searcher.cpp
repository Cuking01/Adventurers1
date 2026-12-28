#include <algorithm>
#include <utility>

struct Streak {
    int count;
    int skill;
    std::pair<const int*, const int*> operator()(const int* first, const int* last) const {
        auto start = std::search_n(first, last, count, skill);
        if (start == last) return {last, last};
        return {start, start + count};
    }
};

int main() {
    const int inputs[] = {1, 1, 2, 2, 2, 3, 2, 2};
    auto end = inputs + 8;
    Streak combo{3, 2};
    auto found = std::search(inputs, end, combo);
    if (found != inputs + 2) return -1;
    if (std::search(found + 1, end, combo) != end) return -2;
    return *found * 10 + int(found - inputs);
}
