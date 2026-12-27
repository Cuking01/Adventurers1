template <class T> constexpr int count(T n) {
    return n + 100;
}
constexpr int twice(int n) {
    return 2 * n;
}
using Action = int (*)(int);
struct Rule {
    Action count;
    constexpr int run() const {
        Action step = count;
        return count(4) + step(3);
    }
};
static_assert(Rule{twice}.run() == 14);
int main() {
    return Rule{twice}.run() + count(1);
}
