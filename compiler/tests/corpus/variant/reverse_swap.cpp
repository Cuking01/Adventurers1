#include <algorithm>
#include <variant>

namespace game {
struct Move {
    int to;
    Move(int n) : to(n) {}
    Move(Move&& other) : to(other.to) { other.to = 0; }
    Move& operator=(Move&&) = delete;
};
void swap(Move& a, Move& b) { std::swap(a.to, b.to); }
} // namespace game

int main() {
    using Step = std::variant<int, game::Move>;
    Step moves[]{game::Move{1}, 2, game::Move{3}, game::Move{4}};
    std::reverse(moves, moves + 4);
    if (moves[1].index() != 1 || moves[2].index() != 0) return -1;
    return std::get<1>(moves[0]).to * 1000 + std::get<1>(moves[1]).to * 100 +
           std::get<0>(moves[2]) * 10 + std::get<1>(moves[3]).to;
}
