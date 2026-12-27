#include <algorithm>

namespace rating {
struct Rank {
    int points;
};
constexpr bool operator<(Rank a, Rank b) {
    return a.points < b.points;
}
constexpr Rank operator+(Rank a, Rank b) {
    return Rank{a.points + b.points};
}
constexpr bool operator==(Rank a, Rank b) {
    return a.points == b.points;
}
} // namespace rating

constexpr rating::Rank low{3}, high{7};
static_assert(low + high == rating::Rank{10});
static_assert(std::clamp(low + high, low, high).points == 7);
constexpr int floor(int n) {
    return std::max(rating::Rank{n}, low).points;
}
static_assert(floor(2) == 3 && floor(4) == 4);
int main() {
    return floor(2) + floor(5);
}
