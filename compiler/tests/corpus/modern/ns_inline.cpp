namespace world::inline v2::rules {
struct Turn {
    int n;
};
constexpr int score(Turn t) {
    return t.n + 1;
}
} // namespace world::inline v2::rules
namespace world::v2::rules {
constexpr int scale(Turn t) {
    return score(t) * 2;
}
} // namespace world::v2::rules
static_assert(world::rules::scale(world::rules::Turn{2}) == 6);
int main() {
    world::rules::Turn t{3};
    return score(t) + world::v2::rules::scale(t);
}
