template <class... Ts> constexpr int assoc(Ts... xs) {
    return (... - xs) * 100 + (xs - ...);
}
template <class... Ts> constexpr int seeded(Ts... xs) {
    return (50 - ... - xs) + (xs - ... - 5);
}
static_assert(assoc(7, 4, 2) == 105);
static_assert(seeded() == 55);
static_assert(seeded(7, 4, 2) == 37);
int main() {
    return assoc(6) + seeded(8, 2) + seeded();
}
