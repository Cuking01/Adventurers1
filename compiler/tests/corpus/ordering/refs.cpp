template <class T> int ref(T&) {
    return 1;
}
template <class T> int ref(const T&) {
    return 2;
}
template <class T> int ref(T&&) {
    return 3;
}
int main() {
    int x = 1;
    const int y = 2;
    return ref(x) * 100 + ref(y) * 10 + ref(3);
}
