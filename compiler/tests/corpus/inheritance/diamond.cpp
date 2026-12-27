struct Pool {
    int value = 1;
};

struct Mana : Pool {};
struct Stamina : Pool {};
struct Actor : Mana, Stamina {};

void restore(Pool& pool, int n) { pool.value += n; }

int main() {
    Actor actor;
    Mana& mana = actor;
    Stamina& stamina = actor;
    restore(mana, 4);
    restore(stamina, 8);
    return mana.value * 100 + stamina.value;
}
