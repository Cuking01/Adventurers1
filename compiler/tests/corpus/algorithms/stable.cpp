#include <algorithm>

struct Candidate {
    int hp;
    int slot;
    bool operator<(const Candidate& other) const { return hp < other.hp; }
};

int main() {
    Candidate targets[] = {{3, 1}, {1, 2}, {3, 3}, {2, 4}, {1, 5}};
    std::stable_sort(targets, targets + 5);
    int order = 0;
    for (const Candidate& t : targets) order = order * 10 + t.slot;
    return order;
}
