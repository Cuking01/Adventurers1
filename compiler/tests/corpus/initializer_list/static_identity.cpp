#include <initializer_list>

constexpr std::initializer_list<int> turns = {3, 5, 7, 9};
constexpr auto alias = turns;
constexpr auto middle = alias.begin() + 1;
constexpr auto stop = turns.end();
constexpr std::initializer_list<int> empty = {};
static_assert(turns.size() == 4 && *middle == 5 && middle[1] == 7);
static_assert(stop - middle == 3 && turns.begin() == alias.begin());
static_assert(empty.size() == 0 && empty.begin() == empty.end());

constexpr int total(std::initializer_list<int> items) {
    int result = 0;
    for (int n : items)
        result += n;
    return result;
}
static_assert(total(alias) == 24);
int main() {
    auto second = alias;
    if (second.begin() != turns.begin() || second.end() != stop) return -1;
    return total(second) * 100 + middle[1] * 10 + stop[-1];
}
