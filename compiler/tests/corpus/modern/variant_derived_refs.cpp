#include <utility>
#include <variant>

using Choice = std::variant<int, bool>;
struct Command : Choice {
    explicit Command(int value) : Choice(value) {}
};
struct Planned : Command {
    explicit Planned(int value) : Command(value) {}
};
struct Category {
    template <class T> int operator()(T&) const { return 1; }
    template <class T> int operator()(const T&) const { return 2; }
    template <class T> int operator()(T&&) const { return 3; }
    template <class T> int operator()(const T&&) const { return 4; }
};

int main() {
    Planned source(13);
    const Command target(7);
    int code = 1000 * std::visit<int>(Category{}, source) + 100 * std::visit<int>(Category{}, target);
    code += 10 * std::visit<int>(Category{}, std::move(source));
    code += std::visit<int>(Category{}, std::move(target));
    int sum = std::visit<int>([](auto a, auto b) { return a + b; }, std::move(source), target);
    return 100 * code + sum;
}
