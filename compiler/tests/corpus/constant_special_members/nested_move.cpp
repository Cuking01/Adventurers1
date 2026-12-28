#include <utility>
struct Piece {
    int n;
    constexpr Piece(int x) : n(x) {}
    Piece(const Piece&) = delete;
    constexpr Piece(Piece&& source) : n(source.n + 1) { source.n = 0; }
};
struct Set {
    Piece pieces[2];
};
constexpr int run() {
    Set first{{Piece{4}, Piece{8}}};
    Set second = std::move(first);
    return second.pieces[0].n * 10 + second.pieces[1].n + first.pieces[1].n;
}
static_assert(run() == 59);
int main() {
    return run();
}
