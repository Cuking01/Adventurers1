#include <algorithm>
#include <variant>

struct Use {
    int slot;
    bool operator<(const Use& other) const { return slot < other.slot; }
};

using Plan = std::variant<std::monostate, int, Use>;

struct Code {
    int operator()(std::monostate) const { return 0; }
    int operator()(int wait) const { return wait; }
    int operator()(Use skill) const { return 5 + skill.slot; }
};

int main() {
    Plan turns[]{Use{2}, 3, Use{1}, std::monostate{}, 1, Use{0}};
    std::sort(turns, turns + 6);
    int result = 0;
    for (const auto& turn : turns) result = 10 * result + std::visit(Code{}, turn);
    return result;
}
