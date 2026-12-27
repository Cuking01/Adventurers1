constexpr int select(int value, bool active) {
    int* p = active ? &value : nullptr;
    if (!p) return 0;
    *p += 2;
    const int* read = p;
    return read != nullptr && p == read ? *read : -1;
}
static_assert(select(3, true) == 5);
static_assert(select(8, false) == 0);
int main() {
    return select(7, true);
}
