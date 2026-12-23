#pragma once

#include <array>
#include <cstddef>
#include <numeric>

namespace adventure {

class SkillPoints {
public:
    static constexpr std::size_t count = 5;
    static constexpr int budget = 3;
    static constexpr int max_rank = 2;

    [[nodiscard]] int remaining() const {
        return budget - std::accumulate(ranks_.begin(), ranks_.end(), 0);
    }

    [[nodiscard]] int rank(std::size_t slot) const { return ranks_.at(slot); }

    bool invest(std::size_t slot) {
        if (slot >= count || ranks_[slot] == max_rank || remaining() == 0) return false;
        ++ranks_[slot];
        return true;
    }

    bool refund(std::size_t slot) {
        if (slot >= count || ranks_[slot] == 0) return false;
        --ranks_[slot];
        return true;
    }

private:
    std::array<int, count> ranks_{};
};

} // namespace adventure
