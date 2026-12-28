struct Proxy;
struct Action {
    int score;
    constexpr Action(int n) : score(n) {}
    constexpr Action(const Proxy&);
};
struct Proxy {
    int n;
    constexpr operator Action() { return {n + 10}; }
};
constexpr Action::Action(const Proxy& p) : score(p.n) {}
struct Manual {
    int n;
    constexpr explicit operator Action() const { return {n + 20}; }
};
constexpr int exam() {
    Proxy p{2};
    const Proxy fixed{4};
    Action a = p;
    Action b(p);
    Action c{p};
    Action d = fixed;
    Action e = static_cast<Action>(Manual{5});
    return a.score * 10000 + b.score * 1000 + c.score * 100 + d.score * 10 + e.score;
}
static_assert(exam() == 133265);
int main() {
    return exam();
}
