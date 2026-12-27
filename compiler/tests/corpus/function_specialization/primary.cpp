template <class T, class U = int> int combine(T x, U y) {
    return int(x + y);
}
template <> int combine<int>(int a, double b) {
    return int(a * b);
}
template <> int combine<>(int a, int b) {
    return a - b;
}
int main() {
    return combine(7, 3) + combine(7, 3.0) + combine(7.0, 3);
}
