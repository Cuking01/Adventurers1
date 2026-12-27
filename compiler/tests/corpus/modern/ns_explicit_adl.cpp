namespace actor {
struct Unit {
    int hp;
};
template <int Amount> constexpr int shield(Unit u) {
    return u.hp + Amount;
}
} // namespace actor
template <class T> constexpr int run(T target) {
    return shield<3>(target);
}
static_assert(run(actor::Unit{8}) == 11);
int main() {
    return shield<5>(actor::Unit{3});
}
