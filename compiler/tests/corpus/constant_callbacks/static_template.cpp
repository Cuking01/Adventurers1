struct Rule {
    int threshold;
    template <class T> static constexpr T twice(T n) { return n + n; }
};
constexpr auto scale = &Rule{}.twice<int>;
constexpr int run() {
    Rule r{2};
    auto step = r.twice<int>;
    auto other = &r.template twice<int>;
    bool high = r.threshold < 5 > 0;
    return high && step == other ? step(scale(2)) : 0;
}
static_assert(run() == 8);
int main() {
    return run() + Rule{}.twice<int>(4);
}
