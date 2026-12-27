constexpr void replace(int** out, int* next) {
    **out += 2;
    *out = next;
}
constexpr int work() {
    int a = 4, b = 8;
    int* current = &a;
    auto link = &current;
    int*** indirect = &link;
    replace(*indirect, &b);
    ***indirect += a;
    return *current + a;
}
static_assert(work() == 20);
int main() {
    return work();
}
