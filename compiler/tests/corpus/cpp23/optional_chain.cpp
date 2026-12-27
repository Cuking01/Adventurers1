#include <optional>
#include <utility>

struct Skill {
    int damage;
    int score() const { return damage * 2; }
};

int main() {
    std::optional<Skill> ready(std::in_place, Skill{7});
    std::optional<Skill> cooling;
    int calls = 0;
    auto choose = [&](int power) {
        ++calls;
        return std::optional<int>(power + 1);
    };
    auto skip = [&] {
        calls += 10;
        return std::optional<int>(2);
    };
    auto a = ready.transform(&Skill::score).and_then(choose).or_else(skip);
    auto b = cooling.transform(&Skill::score).and_then(choose).or_else(skip);
    if (calls != 11 || *a != 15 || *b != 2) return -1;
    auto missing = ready.and_then([](Skill& v) {
        v.damage += 1;
        return std::optional<bool>();
    });
    if (missing || ready->damage != 8) return -2;
    return calls * 100 + *a * 10 + *b;
}
