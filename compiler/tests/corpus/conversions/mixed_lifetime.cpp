int live = 0, made = 0;
struct Pick {
    int n;
    Pick(int i) : n(i) {
        ++live;
        ++made;
    }
    Pick(const Pick&) = delete;
    Pick(Pick&&) = delete;
    ~Pick() { --live; }
};
Pick select(bool first, bool left) {
    if (first) return left ? Pick{7} : 12;
    return left ? 9 : Pick{6};
}
struct Report {
    int& rank;
    operator int&() { return rank; }
};
int main() {
    int a = 3, b = 1;
    Report proxy{a};
    {
        Pick choice = select(true, false);
        Pick other = select(false, false);
        if (live != 2 || made != 2) return -1;
        (choice.n > other.n ? proxy : b) += choice.n;
        (other.n == 6 ? b : proxy) += other.n;
    }
    return a * 100 + b * 10 + made + live;
}
