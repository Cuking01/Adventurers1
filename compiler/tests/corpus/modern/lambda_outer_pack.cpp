template <class... T> int sum(T... args) {
    return (0 + ... + args);
}
template <class... T> int outer(T... args) {
    auto f = [&]<class U>(U factor) { return sum(args...) * factor; };
    return f(3);
}
int main() {
    return outer(1, 2, 3);
}
