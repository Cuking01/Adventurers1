struct Rule {
    static constexpr int limit = 9;
    int adjustment;
    constexpr int run() const {
        int limit = 3;
        auto score = [=](auto n) { return n * limit + adjustment; };
        return score(2) + Rule::limit;
    }
    constexpr int add(int limit) const {
        return [=] { return limit + adjustment; }();
    }
};
static_assert(Rule{2}.run() == 17 && Rule{2}.add(5) == 7);
int main() {
    return Rule{3}.run() + Rule{3}.add(4);
}
