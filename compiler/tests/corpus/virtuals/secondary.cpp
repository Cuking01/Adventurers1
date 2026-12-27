struct Priorities {
    int weight = 3;
    virtual int score(int bonus) const = 0;
};

struct Reserve {
    int cost = 8;
    virtual int score(int bonus) const = 0;
};

struct Combo final : Priorities, Reserve {
    int damage = 20;
    int score(int bonus) const override { return damage + bonus + weight - cost; }
};

struct Idle : Reserve {
    int score(int bonus) const override { return bonus - cost; }
};

int rate(const Reserve* r) { return r->score(6); }

int main() {
    Combo combo;
    Idle idle;
    Reserve* secondary = &combo;
    secondary->cost = 5;
    Priorities& first = combo;
    return rate(secondary) * 1000 + first.score(1) * 10 + rate(&idle);
}
