int score(double) {
    return 1;
}
template <class T> struct Rule {
    int run(T n) const { return score(n); }
    int score(int n) const { return n; }
};
struct Unit {
    int rank = bonus(2);
    static int bonus(int n) { return n; }
};
int main() {
    return Rule<int>{}.run(40) + Unit{}.rank;
}
