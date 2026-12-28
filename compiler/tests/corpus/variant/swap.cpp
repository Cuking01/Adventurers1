#include <utility>
#include <variant>

struct Action {
    static int live;
    int target;
    explicit Action(int n) : target(n) { ++live; }
    Action(const Action&) = delete;
    Action(Action&& other) : target(other.target) {
        ++live;
        other.target = 0;
    }
    Action& operator=(Action&& other) {
        target = other.target;
        other.target = 0;
        return *this;
    }
    ~Action() { --live; }
};
int Action::live = 0;

int main() {
    using Plan = std::variant<std::monostate, Action, Action>;
    int result = 0;
    {
        Plan a(std::in_place_index<1>, 3), b(std::in_place_index<2>, 7);
        Plan c;
        a.swap(b);
        if (a.index() != 2 || b.index() != 1 || Action::live != 2) return -1;
        std::swap(a, c);
        if (a.index() != 0 || c.index() != 2 || Action::live != 2) return -2;
        a.emplace<1>(8);
        using std::swap;
        swap(b, a);
        if (Action::live != 3) return -3;
        result = std::get<1>(a).target * 100 + std::get<1>(b).target * 10 + std::get<2>(c).target;
    }
    return Action::live == 0 ? result : -4;
}
