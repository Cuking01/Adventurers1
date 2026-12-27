constexpr int& ref(int& n) {
    return n;
}
constexpr auto update = &ref;
constexpr int run() {
    int n = 3;
    update(n) += 7;
    return n;
}
static_assert(run() == 10);
int main() {
    return run();
}
