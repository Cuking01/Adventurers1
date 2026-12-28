#include <utility>
#include <variant>

struct Charge {
    int value;
    explicit Charge(int n) : value(n) {}
    Charge(const Charge&) = delete;
    Charge(Charge&& other) : value(other.value) { other.value = 0; }
};

struct Transfer {
    Transfer() = default;
    Transfer(const Transfer&) = delete;
    int operator()(Charge& destination, const Charge& from) & { return destination.value + from.value; }
    int operator()(Charge& destination, Charge&& from) && {
        Charge spent(std::move(from));
        return destination.value += spent.value;
    }
};

int category(int&) {
    return 1;
}
int category(const int&) {
    return 2;
}
int category(int&&) {
    return 3;
}
int category(const int&&) {
    return 4;
}

int main() {
    using Item = std::variant<Charge>;
    Item destination(std::in_place_index<0>, 2), source(std::in_place_index<0>, 6);
    const Item& view = source;
    // Mixed references to the same object remain aliases. Forwarding an
    // rvalue does not itself move from it.
    auto check = [](Charge& source, const Charge& view, Charge&& to, const Charge&& from) {
        return &source == &view && &from == &view && to.value == 2;
    };
    if (!std::visit(check, source, view, std::move(destination), std::move(view))) return -3;

    Transfer inspect;
    int before = std::visit(inspect, destination, view);
    if (before != 8 || std::get<0>(source).value != 6) return -1;
    int after = std::visit(Transfer{}, destination, std::move(source));
    if (after != 8 || std::get<0>(source).value != 0) return -2;
    return category(std::visit(&Charge::value, source)) * 1000 +
           category(std::visit(&Charge::value, view)) * 100 +
           category(std::visit(&Charge::value, std::move(source))) * 10 +
           category(std::visit(&Charge::value, std::move(view)));
}
