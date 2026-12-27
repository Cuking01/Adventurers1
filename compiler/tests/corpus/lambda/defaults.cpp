int main() {
    int priority = 5;
    int n = 2;
    auto update = [&, n](int x) { return priority += n * x; };
    auto remember = [=](int y) { return priority + n + y; };
    n = 6;
    int previous = update(3);
    return remember(2) * 100 + previous * 10 + priority;
}
