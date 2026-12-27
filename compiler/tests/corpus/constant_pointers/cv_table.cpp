constexpr int add(const int* const* p, int n) {
    int result = 0;
    for (int i = 0; i < n; ++i)
        if (p[i]) result += *p[i];
    return result;
}
constexpr int run() {
    int value = 7;
    int* data[] = {&value, nullptr, &value};
    return add(data, 3);
}
static_assert(run() == 14);
int main() {
    return run();
}
