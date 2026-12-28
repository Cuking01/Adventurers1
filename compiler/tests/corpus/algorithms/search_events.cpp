#include <algorithm>

struct Event {
    int actor;
    int skill;
};
bool uses(const Event& e, int skill) {
    return e.skill == skill;
}

int main() {
    Event log[] = {{3, 1}, {1, 2}, {1, 4}, {2, 4}, {0, 1}, {4, 2}, {1, 2}};
    const int combo[] = {1, 2};
    auto end = log + 7;
    auto next = std::find_first_of(log + 2, end, combo, combo + 2, uses);
    auto first = std::search(log, end, combo, combo + 2, uses);
    auto last = std::find_end(log, end, combo, combo + 2, uses);
    auto repeated = std::search_n(log, end, 2, 4, uses);
    auto sameActor =
        std::adjacent_find(log, end, [](const Event& a, const Event& b) { return a.actor == b.actor; });
    if (first != log || last != next || last != log + 4) return -1;
    if (repeated != log + 2 || sameActor != log + 1) return -2;
    // The pair is in input order even though its iterators have distinct types.
    auto diff = std::mismatch(log + 1, end, combo + 1, combo + 2, uses);
    if (diff.first != repeated || diff.second != combo + 2) return -3;
    return 100 * first->actor + 10 * repeated->skill + sameActor->actor;
}
