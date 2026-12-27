constexpr int twice(int n) {
    return n * 2;
}
struct Costs {
    static constexpr int flat = 4;
    static constexpr auto scale = &twice;
};
constexpr Costs next(int& visits) {
    ++visits;
    return {};
}
constexpr int total() {
    int visits = 0;
    int flat = next(visits).flat;
    // The object expression is sequenced before the argument of the callback.
    int value = next(visits).scale(++visits);
    if (false && next(visits).flat) return -1;
    if (sizeof(next(visits).flat) != sizeof(int)) return -2;
    return visits * 100 + flat * 10 + value;
}
static_assert(total() == 346);
int main() {
    return total();
}
