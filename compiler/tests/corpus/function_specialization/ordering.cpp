template <class T> int rank(T value) {
    return 1;
}
template <class T> int rank(T* value) {
    return 2;
}
template <> int rank(int* value) {
    return *value;
}
int main() {
    int i = 9;
    double d = 2;
    return rank(0) * 100 + rank(&d) * 10 + rank(&i);
}
