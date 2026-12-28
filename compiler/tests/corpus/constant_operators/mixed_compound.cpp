struct Points {
    int n;
    constexpr Points& operator+=(double bonus) {
        n += 2 * int(bonus);
        return *this;
    }
};
constexpr Points& operator+=(Points& p, int& amount) {
    p.n += amount;
    ++amount;
    return p;
}
constexpr Points& left(int& log, Points& p) {
    log += 10;
    return p;
}
constexpr int& right(int& log, int& n) {
    ++log;
    return n;
}
constexpr int check() {
    Points p{3};
    int n = 4, log = 0;
    left(log, p) += right(log, n);
    p += 2.0;
    return log * 100 + p.n * 10 + n;
}
static_assert(check() == 1215);
int main() {
    return check();
}
