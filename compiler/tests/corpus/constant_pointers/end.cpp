constexpr int steps() {
    int data[] = {1, 2, 3};
    int n = 2;
    int* end = &data[++n];
    auto same = &*end;
    int total = 0;
    while (end != data)
        total += *--end;
    return total + (same - data) + n;
}
static_assert(steps() == 12);
int main() {
    return steps();
}
