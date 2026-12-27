template <class T> struct Amount {
    T n;
};
template <class T> constexpr int score(Amount<T> a) {
    return a.n;
}
template <class T> constexpr int add(Amount<T> a, T bonus) {
    return a.n + bonus;
}
struct Attack {
    Amount<int> amount;
};
constexpr int damage(Attack a) {
    return a.amount.n;
}
constexpr int run(int n) {
    return score<int>({n}) * 100 + add({n}, 2) * 10 + damage({{n}});
}
static_assert(run(3) == 353);
int main() {
    return run(5);
}
