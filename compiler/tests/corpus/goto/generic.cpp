struct Unique {
    int n;
    explicit Unique(int value) : n(value) {}
    Unique(const Unique&) = delete;
};
int main() {
    Unique done(7);
    int delta = 5;
    auto score = [=](auto x) {
        if (x > 0) goto done;
        return -1;
    done:
        return int(x) + delta;
    };
    return score(done.n - 3) + score(done.n / 2.0) + done.n;
}
