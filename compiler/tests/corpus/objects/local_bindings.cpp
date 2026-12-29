int rate = 17;
int main() {
    struct Base {
        int get() const { return rate; }
    };
    struct Score;
    using S = Score;
    static int rate = 1;
    using B = Base;
    const int bonus = 4;
    int entries[3]{};
    struct Score {
        int value = rate;
        int get() const { return value + bonus + sizeof(entries) / sizeof(int); }
    };
    return 2 * B{}.get() + S{}.get();
}
