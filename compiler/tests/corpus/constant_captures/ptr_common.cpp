struct Marker {
    int n;
};
struct Cost {
    int cost;
};
struct Skill : Marker, Cost {};
constexpr int run(bool choose) {
    Skill skill{{5}, {17}};
    Cost backup{8};
    const Cost* pointer = &skill;
    auto* selected = choose ? &skill : &backup;
    if (pointer != &skill || &skill != pointer) return -1;
    const auto* other = choose ? pointer : &skill;
    return selected->cost * 10 + other->cost;
}
static_assert(run(true) == 187);
static_assert(run(false) == 97);
int main() {
    return run(true) + run(false);
}
