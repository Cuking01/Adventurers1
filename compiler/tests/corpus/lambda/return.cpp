struct Score {
    int n;
    int next;
};
auto make(int bonus) {
    return [bonus](int n) { return Score{n + bonus, n + 1}; };
}
auto sum(int n) {
    if (n <= 1) return n;
    return n + sum(n - 1);
}
int main() {
    auto f = make(8);
    auto result = f(4);
    return result.n * 100 + result.next + sum(5);
}
