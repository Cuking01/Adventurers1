constexpr auto counter(int& ticks) {
    return [&ticks](int step) { ticks += step; };
}
constexpr int turn(int amount) {
    auto spend = counter(amount);
    spend(-2);
    spend(-3);
    return amount;
}
static_assert(turn(14) == 9);
int main() {
    return turn(20);
}
