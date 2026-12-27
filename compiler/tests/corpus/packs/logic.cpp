int log = 0;
bool check(int x) {
    log = log * 10 + x;
    return x != 0;
}
template <class... Ts> bool all(Ts... v) {
    return (... && check(v));
}
template <class... Ts> bool any(Ts... v) {
    return (check(v) || ...);
}
template <class... Ts> void visit(Ts... v) {
    (check(v), ...);
}
int main() {
    if (!all() || any()) return 1;
    visit();
    if (all(1, 2, 0, 7) || !any(0, 4, 5)) return 2;
    visit(5, 6, 7);
    return log;
}
