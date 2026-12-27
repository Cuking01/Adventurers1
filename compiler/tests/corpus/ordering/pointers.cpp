template <class T> int which(T x) {
    return 0;
}
template <class T> int which(T* x) {
    return 1;
}
template <class T> int which(const T* x) {
    return 2;
}
template <class T, class U> int same(T, U) {
    return 3;
}
template <class T> int same(T, T) {
    return 4;
}
template <class T> int bind(T&) {
    return 5;
}
template <class T> int bind(T&&) {
    return 6;
}
template <class T> struct Rank {
    static constexpr int value = 0;
};
template <class T> struct Rank<T*> {
    static constexpr int value = 1;
};
template <class T> struct Rank<const T*> {
    static constexpr int value = 2;
};
int main() {
    int i = 0;
    const int j = 1;
    int (*p)(const int*) = which;
    return which(i) + 10 * which(&i) + 100 * which(&j) + 1000 * same(i, j) + 10000 * same(1, 4.) + bind(i) +
           bind(1) + p(&j) + Rank<const int*>::value;
}
