constexpr int& at(int* first, int i) {
    return first[i];
}
constexpr int* shift(int* first) {
    return first + 2;
}
constexpr int update() {
    int items[] = {2, 3, 4, 5};
    int* p = items;
    int& middle = at(p, 1);
    middle += 3;
    auto* end = shift(&items[1]);
    *end = *(end - 1) + middle;
    return items[3] * 10 + *++p;
}
static_assert(update() == 106);
int main() {
    return update();
}
