#include <initializer_list>

using Row = std::initializer_list<int>;
constexpr std::initializer_list<Row> board{{2}, {}, {3, 4, 5}};
constexpr auto last = board.begin()[2];
constexpr auto first = {6, 8, 10};
constexpr auto second = Row{7, 9};
static_assert(board.size() == 3 && board.begin()[1].size() == 0);
static_assert(last.begin() == board.begin()[2].begin() && last.begin()[1] == 4);
static_assert(first.size() == 3 && second.size() == 2);
int main() {
    static constexpr Row extra{3, 6};
    static_assert(extra.begin()[1] == 6);
    int result = 0;
    for (auto row : board)
        for (int cell : row)
            result += cell;
    return result * 1000 + first.begin()[1] * 100 + second.begin()[0] * 10 + extra.begin()[1];
}
