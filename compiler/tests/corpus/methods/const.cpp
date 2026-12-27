struct Target {
    int hp = 7;
    int& health() { return hp; }
    int health() const { return hp + 1; }
};

int read(const Target& t) { return t.health(); }

int main() {
    Target t;
    t.health() += 4;
    Target* p = &t;
    p->health() *= 2;
    return t.hp * 100 + read(t);
}
