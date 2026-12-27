constexpr int read(int n) {
    if (n > 0) goto active;
    return 4;
active:
    return n + 3;
}
static_assert(read(0) == 4);
int main() {
    return read(2);
}
