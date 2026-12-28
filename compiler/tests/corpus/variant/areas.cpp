#include <initializer_list>
#include <variant>

struct Area {
    int total = 0;
    Area(std::initializer_list<int> slots, int scale = 1) {
        for (int slot : slots)
            total += slot * scale;
    }
    Area(const Area&) = delete;
    Area(Area&&) = delete;
};
using Action = std::variant<int, Area>;

int main() {
    Action first(std::in_place_type<Area>, {1, 2, 3}, 4);
    Action second(std::in_place_index<1>, {5, 7});
    int start = std::get<Area>(first).total + std::get<1>(second).total;
    first = 2;
    auto& result = first.emplace<Area>({2, 3}, 3);
    if (&result != &std::get<Area>(first)) return -1;
    int replaced = second.emplace<1>({4, 1}).total;
    std::initializer_list<int> empty;
    if (second.emplace<1>(empty, 7).total != 0) return -2;
    return 1000 * start + 10 * result.total + replaced;
}
