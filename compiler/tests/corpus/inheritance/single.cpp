class Stat {
protected:
    int base;
public:
    explicit Stat(int x) : base(x) {}
    int score() const { return base; }
};

struct Boost : public Stat {
    int offset;
    Boost(int x, int n) : Stat(x), offset(n) {}
    void improve() { ++base; }
    int score() const { return Stat::score() + offset; }
};

int plain(const Stat& s) { return s.score(); }

int main() {
    Boost boosted(7, 4);
    boosted.improve();
    return plain(boosted) * 100 + boosted.score();
}
