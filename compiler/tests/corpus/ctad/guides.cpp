#include <type_traits>
template <class T> struct Meter {
    T level;
    Meter(T x) : level(x) {}
};
Meter(double) -> Meter<int>;
namespace game {
template <class T> struct Move {
    T power;
};
template <class U> Move(U) -> Move<U>;
} // namespace game
int main() {
    Meter count(3.5);
    game::Move attack{5};
    auto copy = game::Move{attack};
    int points = game::Move{7}.power;
    return count.level * 100 + copy.power * 10 + points;
}
