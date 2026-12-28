#include <initializer_list>
#include <variant>

using Slots = std::initializer_list<int>;

struct Count {
    int value;
    Count(Slots& view, int& calls) : value(view.size()) {
        ++calls;
        Slots empty;
        view = empty;
    }
    Count(Slots&& view, int& calls) : value(-1) { ++calls; }
};
struct Temporary {
    int value;
    explicit Temporary(Slots&& view) : value(view.size()) {}
};

int main() {
    using Decision = std::variant<Count, Temporary>;
    int calls = 0;
    Slots original{1, 4};
    Decision value(std::in_place_index<0>, original, calls);
    // Constructing the alternative consumes a copy of the list view.
    if (original.size() != 2 || std::get<Count>(value).value != 2) return -1;
    int a = value.emplace<Count>(Slots{1, 2, 4}, calls).value;
    int b = value.emplace<0>({5, 6}, calls).value;
    // A typed temporary can still use the ordinary forwarding constructor.
    Decision other(std::in_place_type<Temporary>, Slots{});
    int c = other.emplace<Temporary>(Slots{1, 2, 3, 4}).value;
    return 1000 * calls + 100 * a + 10 * b + c;
}
