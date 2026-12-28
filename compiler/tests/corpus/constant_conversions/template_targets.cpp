struct Score {
    int base;
    template <class T> constexpr operator T() const { return T(base); }
    constexpr operator int() const { return base + 4; }
    constexpr int member() const { return operator int() + int(this->operator double()); }
};

template <class T> struct Proposal {
    T score;
};
struct Candidate {
    int score;
    template <class T> constexpr operator Proposal<T>() const { return {T(score)}; }
};

constexpr int take(double d) {
    return int(d);
}
constexpr int run() {
    Score score{5};
    Candidate candidate{8};
    Proposal<int> a = candidate;
    Proposal<double> b = candidate.operator Proposal<double>();
    int bonus = score;
    return bonus + score.member() + take(score) + a.score + int(b.score);
}
static_assert(run() == 44);
int main() {
    return run();
}
