struct Skill {
    int cost;
};
constexpr Skill spell{4};
int points = 1;
constexpr auto counter(int& score, const Skill& skill) {
    return [&score, &skill](int count) { return score += skill.cost * count; };
}
constexpr auto count = counter(points, spell);
constexpr auto copy = count;
constexpr auto read = [&cost = spell.cost] { return cost; };
static_assert(read() == 4);

int main() {
    int n = count(2);
    return n + copy(1) + read();
}
