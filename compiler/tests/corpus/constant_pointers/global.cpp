const int limit = 3;
constexpr bool same() {
    const int* a = &limit;
    const int* b = &limit;
    return a == b;
}
static_assert(same());
int main() {
    return same();
}
