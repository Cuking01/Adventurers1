struct Attack {
    virtual int cost() const = 0;
    virtual int power() const = 0;
    int score() const { return power() - cost(); }
};

struct Spell : Attack {
    int cost() const override { return 3; }
    int power() const override { return 9; }
};

struct Enhanced final : Spell {
    int power() const override { return Spell::power() * 2; }
};

int rank(const Attack& attack) { return attack.score(); }

int main() {
    Spell normal;
    Enhanced upgraded;
    return rank(normal) * 100 + rank(upgraded);
}
