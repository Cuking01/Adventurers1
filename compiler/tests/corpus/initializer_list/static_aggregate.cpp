#include <initializer_list>

using Row = std::initializer_list<int>;
struct Move {
    int price;
    Row slots;
};
struct Cost {
    Row bonuses;
    int base;
};
struct Plan : Cost {
    Move choices[2];
};

constexpr Plan start{{{3, 7}, 2}, {{4, {2, 6}}, {8, {5}}}};
constexpr auto snapshot = start;
constexpr auto last = snapshot.choices[0].slots.end();
constexpr Row columns[] = {{}, {1, 3, 9}};
constexpr std::initializer_list<Move> all = {{4, {3}}, {2, {6, 8}}};
static_assert(start.bonuses.begin()[1] == 7 && last[-1] == 6);
static_assert(snapshot.choices[0].slots.begin() == start.choices[0].slots.begin());
static_assert(columns[0].size() == 0 && columns[1].begin()[2] == 9);
static_assert(all.begin()[1].slots.begin()[1] == 8);

int score(const Plan& plan) {
    int result = plan.base;
    for (auto bonus : plan.bonuses)
        result += bonus;
    for (const auto& move : plan.choices)
        for (auto index : move.slots)
            result += move.price * index;
    return result;
}

int main() {
    static constexpr Move extra{5, {4, 3}};
    static constexpr auto first = extra.slots.begin();
    if (first != extra.slots.begin() || last != start.choices[0].slots.end()) return -1;
    int total = 0;
    for (auto item : all)
        for (auto n : item.slots)
            total += n * item.price;
    return score(snapshot) * 100 + total + first[1] + columns[1].begin()[2];
}
