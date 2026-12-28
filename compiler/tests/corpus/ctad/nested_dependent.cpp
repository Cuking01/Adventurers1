template <class T> struct Team {
    template <class U> struct Score {
        U value;
        explicit Score(U n) : value(n) {}
    };
};
template <class T> int read(T score) {
    typename Team<T>::Score entry(score);
    return int(entry.value);
}
int main() {
    return read(4) + read(6.5);
}
