constexpr int apply(int n) {
    return n + 1;
}
constexpr int apply(double n) {
    return int(n * 2);
}
constexpr int score(int (*callback)(int) = apply) {
    return callback(4);
}
constexpr int scoreOther(int (*callback)(double) = {apply}) {
    return callback(3.5);
}
struct Rule {
    int base;
    constexpr int add(int n) const { return base + n; }
    constexpr int add(double n) const { return base - int(n); }
};
using Method = int (Rule::*)(int) const;
constexpr int via(Method method = {&Rule::add}) {
    return (Rule{4}.*method)(6);
}
static_assert(score() == 5);
static_assert(scoreOther() == 7);
static_assert(via() == 10);
int main() {
    return score() * 100 + scoreOther() * 10 + via();
}
