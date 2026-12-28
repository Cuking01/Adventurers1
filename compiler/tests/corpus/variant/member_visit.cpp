#include <functional>
#include <variant>

struct Unit {
    int hp;
    int& receive(int amount) & {
        hp -= amount;
        return hp;
    }
};

int main() {
    using Target = std::variant<Unit, Unit*, std::reference_wrapper<Unit>>;
    using Damage = std::variant<int, bool>;
    Unit ally{20};
    Target target = &ally;
    Damage damage = 3;
    std::visit(&Unit::receive, target, damage) += 1;
    target = std::ref(ally);
    damage = true;
    int& first = std::visit(&Unit::receive, target, damage);
    if (&first != &ally.hp) return -1;
    target = Unit{15};
    damage = 4;
    auto hit = std::mem_fn(&Unit::receive);
    std::visit(hit, target, damage) -= 2;
    return ally.hp * 100 + std::get<Unit>(target).hp;
}
