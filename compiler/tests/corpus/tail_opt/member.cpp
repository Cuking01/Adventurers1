using U = unsigned long long;
struct Rule {
    U tax, weight;
    U bonus(U a, U n) const { return weight * a + (n ^ tax); }
    U score(U a, U n) const {
        if (!n) return a;
        return score(bonus(a, n), n - 1);
    }
};
const Rule rule{3, 7};
U strategy(U x, U n) {
    return rule.score(x, n);
}

int main() {
    U hash = 0;
    for (U n = 0; n < 16; ++n)
        hash = hash * 7 + strategy(n * 37 + 3, n);
    return int(hash & 65535);
}
