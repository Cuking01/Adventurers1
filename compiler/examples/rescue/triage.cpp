#include "party.hpp"

#include <algorithm>
#include <iterator>
#include <numeric>

struct Candidate {
    unsigned slot;
    int score;
};

Targets prioritize(const Party& party) {
    constexpr int weights[] = {1, 10};
    Candidate candidates[partySize]{};
    unsigned count = 0;
    for (unsigned i = 0; i < partySize; ++i) {
        const Patient& p = party[i];
        if (p.hp == 0 || p.hp == 100) continue;
        int factors[] = {100 - p.hp, p.danger};
        int score = std::transform_reduce(factors, std::end(factors), weights, 0);
        candidates[count++] = Candidate{i + 1, score};
    }

    // Only the best two are observed. Resolve ties even at the cutoff.
    auto better = [](const Candidate& a, const Candidate& b) {
        return a.score == b.score ? a.slot < b.slot : a.score > b.score;
    };
    unsigned take = std::min(2u, count);
    std::ranges::partial_sort(candidates, candidates + take, candidates + count, better);
    return Targets{take ? candidates[0].slot : 0u, take > 1 ? candidates[1].slot : 0u};
}
