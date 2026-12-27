constexpr auto threshold(int price) {
    return [price](auto mana) { return mana >= price; };
}
constexpr auto ready = threshold(20);
static_assert(!ready(19));
static_assert(ready(20.5));
constexpr int charge(int mana) {
    auto stronger = threshold(30);
    return ready(mana) + 2 * stronger(mana);
}
int main() {
    return charge(25) * 10 + charge(40);
}
