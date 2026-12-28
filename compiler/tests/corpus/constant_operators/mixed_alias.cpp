struct Step {
    int n;
    constexpr int operator+(int& x) const {
        x += n;
        return x;
    }
};
constexpr int operator+(int& x, const Step& s) {
    x -= s.n;
    return x;
}
constexpr int operator+(const Step&, double x) {
    return int(x) + 1;
}
constexpr int run() {
    Step s{3};
    int x = 4;
    int a = s + x;
    int b = x + s;
    int c = s + 5.0;
    return a * 100 + b * 10 + c;
}
static_assert(run() == 746);
int main() {
    return run();
}
