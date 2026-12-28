#include <variant>

struct Delay {
    int ticks;
};
struct Use {
    int ability;
};
struct Source {
    int actorSlot;
};
using Action = std::variant<Delay, Use>;

struct Plan : Source, Action {
    Plan(int actor, Delay wait) : Source{actor}, Action(wait) {}
    Plan(int actor, Use skill) : Source{actor}, Action(skill) {}
    // Public metadata need not have the same meaning as Action::index().
    int index() const { return actorSlot; }
};

struct Score {
    int operator()(Delay d, Use skill) const { return 10 * d.ticks + skill.ability; }
    template <class A, class B> int operator()(A, B) const { return -1; }
};
int main() {
    Plan next(3, Delay{2});
    const Plan other(4, Use{7});
    if (!std::holds_alternative<Use>(other) || std::get_if<0>(&other)) return -1;
    if (std::get_if<Use>(&other) != &std::get<1>(other)) return -2;
    if (std::get_if<0>(&next) != &std::get<Delay>(next)) return -3;
    ++std::get<0>(next).ticks;
    if (next.index() != 3 || other.index() != 4) return -4;
    return 100 * next.index() + std::visit(Score{}, next, other);
}
