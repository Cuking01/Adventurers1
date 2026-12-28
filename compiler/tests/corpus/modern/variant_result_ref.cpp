#include <functional>
#include <utility>
#include <variant>

struct Position {
    int slot;
};
struct Cooldown {
    int ticks;
};
struct Skill : Cooldown, Position {};
struct Choose {
    Position& operator()(Position& p) const { return p; }
    Skill& operator()(Skill& s) const { return s; }
};

int main() {
    std::variant<Position, Skill> action = Skill{{4}, {8}};
    Position& target = std::visit<Position&>(Choose{}, action);
    target.slot = 5;
    const Position& view = std::visit<const Position&>(Choose{}, action);
    if (&target != &view || target.slot != 5) return -1;
    int bonus = 3;
    std::visit<int&>([&](auto&) { return std::ref(bonus); }, action) += 2;
    std::variant<Position> cell = Position{7};
    int&& value = std::visit<int&&>(&Position::slot, std::move(cell));
    value++;
    return std::get<Skill>(action).slot * 100 + bonus * 10 + std::get<0>(cell).slot;
}
