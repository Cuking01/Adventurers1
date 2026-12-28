#include <initializer_list>
#include <optional>
using Costs = std::initializer_list<int>;

struct Group {
    int size;
    Group(Costs& ids, int& calls) : size(ids.size()) {
        Costs empty;
        ids = empty;
        ++calls;
    }
    Group(Costs&& ids, int& calls) : size(-1) { ++calls; }
};
struct Direct {
    int size;
    explicit Direct(Costs&& ids) : size(ids.size()) {}
};

int main() {
    Costs slots{1, 2};
    int calls = 0;
    auto first = std::make_optional<Group>(slots, calls);
    if (slots.size() != 2 || first->size != 2) return -1;
    int count = first.emplace(Costs{1, 2, 3}, calls).size;
    auto direct = std::make_optional<Direct>(Costs{2, 4, 6, 8});
    return calls * 100 + 10 * count + direct->size;
}
