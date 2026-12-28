#include <algorithm>
#include <functional>
#include <ranges>

struct Fighter {
    int hp, slot;
};
struct Priority {
    int bias;
    int operator()(const Fighter* who) const { return who->hp + bias * who->slot; }
};
int main() {
    const Fighter party[] = {{10, 1}, {7, 4}, {3, 2}, {5, 3}};
    const Fighter* candidates[] = {party, party + 1, party + 2, party + 3};
    auto end = std::ranges::partial_sort(candidates, candidates + 2, {}, &Fighter::hp);
    if (end != candidates + 4 || candidates[0]->slot != 2 || candidates[1]->slot != 3) return -1;
    auto score = Priority{3};
    auto stop = std::ranges::sort(candidates, std::ranges::greater{}, std::ref(score));
    if (stop != end || candidates[0]->slot != 4 || candidates[3]->slot != 2) return -2;
    return 10 * candidates[1]->slot + candidates[2]->slot;
}
