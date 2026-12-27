#include <functional>
#include <variant>

struct Cell {
    int slot;
};

int main() {
    using Focus = std::variant<Cell, Cell*, std::reference_wrapper<Cell>>;
    Cell ally{5};
    Focus target = Cell{3};
    std::visit(&Cell::slot, target) += 2;
    int first = std::get<0>(target).slot;
    target = &ally;
    std::visit(&Cell::slot, target) *= 3;
    target = std::ref(ally);
    std::visit(&Cell::slot, target) += 1;
    return first * 100 + ally.slot;
}
