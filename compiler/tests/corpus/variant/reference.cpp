#include <type_traits>
#include <utility>
#include <variant>

struct Choose {
    int target;
};
struct Heal {
    int target;
    int amount;
};

int target(int&) {
    return 1;
}
int target(const int&) {
    return 2;
}
int target(int&&) {
    return 3;
}
int target(const int&&) {
    return 4;
}

int main() {
    std::variant<Choose, Heal> action = Heal{2, 7};
    auto selected = [](auto& x) -> int& { return x.target; };
    std::visit(selected, action) = 5;
    if (std::get<Heal>(action).target != 5) return -1;
    std::variant<int, double> amount = 8;
    const auto& view = amount;
    return target(std::get<0>(amount)) * 1000 + target(std::get<int>(view)) * 100 +
           target(std::get<int>(std::move(amount))) * 10 + target(std::get<0>(std::move(view)));
}
