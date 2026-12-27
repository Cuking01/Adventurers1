struct Rule {
    int score;
    constexpr int read() const { return score; }
    static constexpr int read(const Rule* p) { return p->score + 5; }
};
constexpr int (*outside)(const Rule*) = &Rule::read;
constexpr int (Rule::*inside)() const = &Rule::read;
constexpr int query() {
    Rule rule{7};
    return Rule::read(&rule) + rule.read() + rule.read(&rule) + outside(&rule) + (rule.*inside)();
}
static_assert(query() == 50);
int main() {
    return query();
}
