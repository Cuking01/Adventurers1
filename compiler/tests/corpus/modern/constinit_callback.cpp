using Fn = int(int);
constexpr int boost(int x) {
    return 3 * x;
}
constinit Fn& first = boost;
constinit auto& second = boost;
constinit Fn&& third = boost;
int start = first(4);
int main() {
    return third(second(start)) + (&first == &boost);
}
