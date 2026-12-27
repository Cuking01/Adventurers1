struct Rule {
    int n;
    template <class T> constexpr auto resolve(T m) const { return n + m; }
};
constexpr auto operation = &Rule::resolve<int>;
constexpr int run(const Rule& r) {
    return (r.*operation)(4);
}
static_assert(run(Rule{8}) == 12);
int main() {
    return run(Rule{5});
}
