#pragma once

#include <array>
#include <algorithm>

namespace adventure {
// Positions are numbered from the head of the line, including fallen units.
struct Formation {
    static constexpr int capacity = 5;
    int size = capacity;
    std::array<bool, capacity> fallen{};

    constexpr bool contains(int pos) const { return pos >= 0 && pos < size; }
    constexpr bool alive(int pos) const { return contains(pos) && !fallen[pos]; }
    constexpr bool anyAlive() const {
        for (int i = 0; i < size; ++i) if (alive(i)) return true;
        return false;
    }
    constexpr bool covers(int first, int width, int pos) const {
        return contains(pos) && pos >= first && pos < first + width;
    }
    constexpr bool hits(int first, int width, int pos) const {
        return covers(first, width, pos) && alive(pos);
    }
    constexpr void resize(int delta) {
        const int next = std::clamp(size + delta, 1, capacity);
        if (next != size) *this = Formation{next};
    }
};
} // namespace adventure
