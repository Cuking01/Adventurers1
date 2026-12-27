#include <algorithm>
constexpr int first(int minimum) {
    int mana[] = {3, 7, 8, 10};
    auto enough = [=](auto available) { return available >= minimum; };
    auto found = std::find_if(mana, mana + 4, enough);
    return (found - mana) * 10 + std::count_if(mana, mana + 4, enough);
}
constexpr int score = first(6);
static_assert(score == 13);
int main() {
    return score * 100 + first(8);
}
