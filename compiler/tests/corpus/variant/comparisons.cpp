#include <limits>
#include <variant>

using Priority = std::variant<std::monostate, int, int, double>;
constexpr std::monostate empty;
static_assert(empty == empty && empty <= empty && empty >= empty);
static_assert(!(empty != empty || empty < empty || empty > empty));

int compare(const Priority& a, const Priority& b) {
    return int(a == b) + 2 * (a != b) + 4 * (a < b) + 8 * (a > b) + 16 * (a <= b) + 32 * (a >= b);
}

int main() {
    Priority none;
    Priority first(std::in_place_index<1>, 20);
    Priority next(std::in_place_index<1>, 21);
    Priority later(std::in_place_index<2>, 20);
    Priority last = -90.0;
    if (compare(none, none) != 49 || compare(none, first) != 22) return -1;
    if (compare(first, next) != 22 || compare(next, first) != 42) return -2;
    if (compare(first, later) != 22 || compare(later, last) != 22) return -3;
    // <= and >= are not negations of > and < for an unordered value.
    Priority nan = std::numeric_limits<double>::quiet_NaN();
    if (compare(nan, last) != 2 || compare(nan, nan) != 2) return -4;
    return compare(first, first) * 100 + compare(last, first);
}
