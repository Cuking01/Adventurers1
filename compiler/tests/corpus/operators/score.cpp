struct Score {
    int value;
    Score& operator+=(const Score& x) {
        value += x.value;
        return *this;
    }
    bool operator<(const Score& x) const { return value < x.value; }
};

Score operator+(Score a, const Score& b) {
    a += b;
    return a;
}

int main() {
    Score a{3};
    Score b{5};
    Score c = a + b;
    (c += a) += b;
    if (b < c) return c.value * 100 + a.value * 10 + b.value;
    return -1;
}
