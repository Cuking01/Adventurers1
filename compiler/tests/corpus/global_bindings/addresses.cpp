struct Values {
    int first, second;
};
Values stats{3, 5};
auto [a, b] = stats;
auto& [first, second] = stats;
int row[] = {1, 2, 3};
auto [x, y, z] = row;
auto& [j, k, l] = row;
auto pa = &a;
auto pb = &b;
constexpr auto ps = &second;
auto pz = &z;
constexpr auto pk = &k;
constexpr bool shape() {
    return sizeof(a) == sizeof(int) && sizeof(y) == sizeof(int);
}
static_assert(shape());
static_assert(ps == &stats.second);
static_assert(pk == row + 1);
int main() {
    ++*pa;
    *ps += 3;
    *pz += *pk;
    if (pa == pb || pz - &x != 2) return -2;
    if (&a == &first || &b == ps || &y == pk) return -1;
    return a * 100 + stats.second * 10 + z;
}
