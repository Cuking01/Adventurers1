struct Weight {
    int n;
    constexpr operator int() const { return n; }
    constexpr operator double() const { return n + 0.25; }
};

constexpr Weight unit{3};
constexpr int points = unit;
constexpr double decimal = unit;
constexpr double rates[] = {unit, Weight{4}};
constexpr double read(Weight weight) {
    return weight;
}
constexpr int scale(double amount) {
    return int(4 * amount);
}
static_assert(points == 3 && decimal == 3.25);
static_assert(read(unit) == 3.25 && rates[1] == 4.25);
static_assert(scale(unit) == 13 && static_cast<double>(unit) == decimal);
int main() {
    return scale(unit) + int(4 * read(unit));
}
