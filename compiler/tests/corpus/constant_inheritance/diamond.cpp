struct Pool {
    int value = 1;
};
struct Mana : Pool {};
struct Stamina : Pool {};
struct Actor : Mana, Stamina {};
constexpr void restore(Pool& pool, int n) {
    pool.value += n;
}
constexpr Stamina& reserve(Actor& actor) {
    return actor;
}
constexpr int run() {
    Actor actor{};
    Mana& mana = actor;
    Stamina& stamina = reserve(actor);
    restore(mana, 4);
    restore(stamina, 8);
    const auto& after = static_cast<const Stamina&>(actor);
    return actor.Mana::value * 100 + after.value;
}
static_assert(run() == 509);
int main() {
    return run();
}
