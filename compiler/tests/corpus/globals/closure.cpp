auto score = [](auto x) { return x * 3; };
auto initial = score(4);
int add(int x) {
    static auto transform = [x](int y) { return y - x; };
    return transform(score(x));
}
int main() {
    int a = add(2);
    int b = add(5);
    return initial * 1000 + a * 100 + b;
}
