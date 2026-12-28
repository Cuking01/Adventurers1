namespace rules {
struct Policy {
    int bonus = 4;
    int score(int n) const& { return n + bonus; }
};
} // namespace rules
int apply(const rules::Policy& policy, int (rules::Policy::*score)(int) const&, int n) {
    return (policy.*score)(n);
}
int main() {
    return apply(rules::Policy{}, &rules::Policy::score, 7);
}
