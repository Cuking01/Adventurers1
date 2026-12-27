constexpr int adjust(int n) {
    int stats[3] = {n, 6, 7};
    auto [copy, old, limit] = stats;
    auto& [hp, mp, ap] = stats;
    int* first = &hp;
    first[1] += copy;
    ap -= old;
    copy += limit;
    return 100 * copy + mp * 10 + stats[2];
}
static_assert(adjust(3) == 1091);
int main() {
    return adjust(4);
}
