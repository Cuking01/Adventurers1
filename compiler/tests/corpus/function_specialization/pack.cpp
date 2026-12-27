template <class... T> int items(T... t) {
    return (0 + ... + int(t));
}
template <> int items<int, int>(int x, int y) {
    return x * y;
}
template <> int items<>() {
    return 9;
}
int main() {
    return items() + items(3, 4) + items(1, 2, 3);
}
