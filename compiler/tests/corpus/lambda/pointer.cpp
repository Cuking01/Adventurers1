int twice(int (*step)(int), int value) {
    return step(step(value));
}

int main() {
    int (*scale)(int) = [](int x) { return x * 2; };
    int a = twice(scale, 3);
    int b = twice([](int x) { return x + 1; }, 5);
    return a * 10 + b;
}
