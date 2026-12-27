template <class... Ts> int sum(Ts... xs) {
    return (0 + ... + xs);
}
template <class... Ts> int expand(Ts... values) {
    return sum((values + int(sizeof...(Ts)))...) + sum((values * 2)..., 3);
}
template <class... Ts> int assign(Ts&... values) {
    (values = ... = 7);
    return (0 + ... + values);
}
int main() {
    int a = 0, b = 1, c = 2;
    int n = assign(a, b, c);
    return n * 100 + expand(a, b, c) + expand();
}
