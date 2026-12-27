struct Slot {
    int n;
    int m;
};
constexpr Slot table[] = {{4, 7}, {3, 8}};
constexpr auto p = &table[1].m;
static_assert(*p == 8);
int main() {
    return *p + int(p == &table[1].m);
}
