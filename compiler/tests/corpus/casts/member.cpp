struct Unit {
    int hp;
    constexpr void add(int n) { hp += n; }
};
constexpr int update(Unit u) {
    const Unit& view = u;
    const_cast<Unit&>(view).add(3);
    const int Unit::*field = &Unit::hp;
    auto p = const_cast<int Unit::*>(field);
    u.*p += 1;
    return view.hp;
}
static_assert(update(Unit{7}) == 11);
int main() {
    return update(Unit{10});
}
