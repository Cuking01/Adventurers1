struct Ready {
    bool active;
};
constexpr bool operator||(Ready a, Ready b) {
    return a.active || b.active;
}
constexpr Ready probe(int& n) {
    ++n;
    return Ready{false};
}
constexpr int run() {
    int n = 0;
    if (Ready{true} || probe(n)) return n;
    return -1;
}
static_assert(run() == 1);
int main() {
    return run();
}
