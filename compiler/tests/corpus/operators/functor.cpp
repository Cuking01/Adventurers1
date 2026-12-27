struct Threshold {
    int bound;
    int hits = 0;
    bool operator()(int value) {
        if (value < bound) return false;
        ++hits;
        return true;
    }
    explicit operator bool() const { return hits >= 2; }
};

int main() {
    Threshold test{10};
    test(4);
    test(17);
    if (test) return -1;
    test(10);
    return test ? test.hits * 100 + test.bound : -2;
}
