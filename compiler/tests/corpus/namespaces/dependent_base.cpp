int score(int n) {
    return n;
}

struct Policy {
    int score(int n) const { return 2 * n; }
};

template <class T> struct Rules : T {
    int lookup() const { return score(10); }
    int explicitLookup() const { return this->score(10); }
};

template <class T> struct Imported : T {
    using T::score;
    int lookup() const { return score(6); }
};

int main() {
    Rules<Policy> rules;
    return rules.lookup() + rules.explicitLookup() + Imported<Policy>{}.lookup();
}
