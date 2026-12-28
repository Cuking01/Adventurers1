#include <utility>

struct Move {
    int cost;
    int power;
};
struct View {
    const Move& move;
    int& left;
};
int stock[] = {5, 7};
constexpr Move moves[] = {{3, 4}, {2, 6}, {1, 9}};
constexpr View choices[] = {{moves[2], stock[0]}, {moves[1], stock[1]}};
constexpr View copy = choices[1];
constexpr auto first = std::pair<int&, const int&>{stock[0], moves[1].cost};
constinit View current{moves[0], stock[1]};
static_assert(&copy.left == &stock[1] && &copy.move + 1 == &moves[2]);
static_assert(&first.first == &stock[0] && first.second == 2);
static_assert(copy.move.power == 6);

int main() {
    first.first += first.second;
    current.left -= current.move.cost;
    copy.left += choices[0].move.power;
    return choices[0].left + choices[1].left + (&current.left == &stock[1]);
}
