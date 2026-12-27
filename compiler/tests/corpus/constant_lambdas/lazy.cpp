int fromHost(int x) {
    return x + 2;
}
constexpr int pick(bool active) {
    auto damage = [](int x) { return fromHost(x); };
    return active ? damage(3) : 0;
}
static_assert(pick(false) == 0);
int main() {
    return pick(true);
}
