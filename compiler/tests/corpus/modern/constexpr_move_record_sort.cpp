#include <algorithm>
#include <array>
struct Move {
    int score;
    int id;
};
struct Better {
    constexpr bool operator()(const Move& a, const Move& b) const { return a.score > b.score; }
};
constexpr int best() {
    std::array<Move, 3> items{{{2, 1}, {5, 2}, {3, 3}}};
    std::sort(items.begin(), items.end(), Better{});
    return items[0].id * 100 + items[1].id * 10 + items[2].id;
}
static_assert(best() == 231);
int main() {
    return best();
}
