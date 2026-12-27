constexpr int armor = [](int roll) { return roll * 2 + 1; }(6);
static_assert(armor == 13);
constexpr auto damage = [](int base, int bonus) constexpr -> int { return base + bonus; };
constexpr int hit = damage(armor, 5);
static_assert(hit == 18);
int main() {
    return damage(hit, 7);
}
