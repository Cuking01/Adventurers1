class Limits {
    static int seed;
    static int limit;
    static constexpr int offset = 3;
    static constexpr int budget = offset * 2;
    static_assert(budget == 6);
    static int getSeed() { return seed; }
public:
    static int read() { return limit; }
};
int Limits::seed = 13;
int Limits::limit = getSeed() + seed + budget;
int main() { return Limits::read(); }
