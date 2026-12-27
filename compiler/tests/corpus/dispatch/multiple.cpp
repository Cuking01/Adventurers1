struct Targeting {
    int weight = 3;
    virtual int score() const = 0;
};

struct Timing {
    int delay = 2;
    virtual int score() const = 0;
};

struct Strategy final : Targeting, Timing {
    int bonus = 8;
    int score() const override { return weight - delay + bonus; }
};

struct Other final : Timing {
    int score() const override { return delay; }
};

int from_targeting(const Targeting& t) { return t.score(); }
int from_timing(const Timing& t) { return t.score(); }

int main() {
    Strategy s;
    Other o;
    int a = from_targeting(s) + from_timing(s);
    Timing& t = s;
    t.delay = 5;
    int b = from_targeting(s) + from_timing(s);
    return a * 10000 + b * 100 + from_timing(o);
}
