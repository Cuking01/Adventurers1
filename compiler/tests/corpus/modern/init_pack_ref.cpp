template <class... T> int apply(T&... items) {
    auto send = [&... targets = items](int x) { ((targets += x), ...); };
    auto snapshot = [... values{items}, bias = 4]() { return (bias + ... + values); };
    send(3);
    return snapshot();
}
int main() {
    int a = 3, b = 5, c = 9;
    auto old = apply(a, b, c);
    return a + 10 * b + 100 * c + old;
}
