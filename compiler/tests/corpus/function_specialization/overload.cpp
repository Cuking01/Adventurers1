template <class T> int value(T x) {
    return 2;
}
template <> int value<int>(int x) {
    return 3;
}
int value(int x) {
    return 5;
}
int main() {
    return value(1) * 100 + value<int>(1) * 10 + value(3.0);
}
