struct Totals {
    int first, second;
};
constexpr Totals grow(Totals value, int rounds) {
    if (rounds == 0) return value;
    return grow(Totals{value.second, value.first + value.second}, rounds - 1);
}
constexpr auto start = Totals{0, 1};
constexpr auto finish = grow(start, 8);
static_assert(start.second == 1 && finish.first == 21 && finish.second == 34);
int main() {
    return grow(finish, 2).first * 10 + finish.second;
}
