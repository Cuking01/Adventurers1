int plus(int n) {
    return n + 5;
}
template <class F> auto schedule(F&& f) {
    return [&f](int n) { return f(n); };
}
int main() {
    auto callback = schedule(plus);
    return callback(10);
}
