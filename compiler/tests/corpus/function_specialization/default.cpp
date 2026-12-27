template <int N, class T> int scaled(T x, int y = N + 2) {
    return int(x) + y;
}
template <> int scaled<4>(int x, int y) {
    return x * y;
}
int main() {
    return scaled<4>(3) + scaled<4>(3.5);
}
