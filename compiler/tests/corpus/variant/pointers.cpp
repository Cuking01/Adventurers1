#include <variant>

struct Move {
    int pos;
};
using Choice = std::variant<int, Move>;

int main() {
    Choice choice = Move{5};
    const auto& read = choice;
    Choice* empty = nullptr;
    const Choice* other = nullptr;
    if (std::get_if<1>(empty) || std::get_if<int>(other)) return -1;
    if (std::get_if<int>(&choice) || std::get_if<0>(&read)) return -2;
    auto p = std::get_if<Move>(&choice);
    if (!p || p != &std::get<1>(choice)) return -3;
    p->pos += 3;
    const Move* q = std::get_if<1>(&read);
    if (!q || q->pos != 8) return -4;
    choice = 9;
    if (std::get_if<1>(&choice) || !std::get_if<int>(&read)) return -5;
    return *std::get_if<int>(&choice);
}
