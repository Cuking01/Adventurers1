template <class T> int rank(T&) {
    return 1;
}
template <class T, unsigned N> int rank(T (&)[N]) {
    return 2;
}
template <unsigned N> int rank(int (&)[N]) {
    return 3;
}
int main() {
    int n = 0;
    int row[3] = {};
    char name[4] = {};
    return rank(n) * 100 + rank(name) * 10 + rank(row);
}
