struct Rank {
    int n;
    operator int() const { return n; }
};
int cost(double) { return 100; }
int cost(int n) { return n + 2; }
int price(const double& x) { return int(x*2); }
int main() {
    const Rank r{5};
    int points = r;
    double v = r;
    points += r;
    if (r) points += +r;
    return cost(r) + price(r) + int(v) + points + (r + 2) * 2 - r + (r > 3);
}
