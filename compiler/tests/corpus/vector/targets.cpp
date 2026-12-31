#include <vector>
#if __has_include(<inplace_vector>)
#include <inplace_vector>
template<class T, unsigned N> using Slots = std::inplace_vector<T, N>;
#else
template<class T, unsigned N> using Slots = std::vector<T>;
#endif

struct Target { int id, score; };

// Build and discard a small candidate list for each decision.
int select_target(int blocked) {
    Slots<Target, 5> candidates;
    for (int slot = 0; slot < 5; ++slot) {
        if (slot == blocked) continue;
        candidates.push_back({slot, (slot * 9 + blocked) % 19});
    }
    int best = 0;
    for (unsigned n = 1; n < candidates.size(); ++n)
        if (candidates[n].score > candidates[best].score) best = int(n);
    return candidates[best].id;
}

template<class List>
int filter(List& targets) {
    targets.reserve(32);
    for (int i = 0; i < 32; ++i) targets.push_back({i, i * 2});
    targets.erase(targets.begin() + 16, targets.end());
    if (targets.size() != 16 || targets.back().score != 30) return -1;
    targets.resize(8);
    if (targets.size() != 8 || targets.back().score != 14) return -2;
    auto count = std::erase_if(targets, [](const Target& t) { return t.id % 2 == 0; });
    if (count != 4 || targets.front().id != 1 || targets.back().id != 7) return -3;
    targets.clear();
    if (!targets.empty() || targets.capacity() < 32) return -4;
    targets.push_back({5, 12});
    return targets.front().score;
}

int main() {
    std::vector<Target> dynamic;
    Slots<Target, 32> fixed;
    if (filter(dynamic) != 12 || filter(fixed) != 12) return -1;
    int result = 0;
    for (int i = 0; i < 24; ++i) result += select_target(i % 5);
    return result;
}
