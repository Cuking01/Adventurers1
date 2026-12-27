template <class T> struct Score {
    int rank(T x) const { return int(x) * 2; }
};
template <class... T> struct Strategies : Score<T>... {
    using Score<T>::rank...;
};
int main() {
    Strategies<int, double> s;
    return s.rank(6) + s.rank(2.0);
}
