template <class T> struct Stats {
    template <class U> struct Combo {
        T bonus;
        U n;
        T total() const { return bonus + T(n); }
    };
};
template <class T> int count(T t) {
    typename Stats<T>::template Combo<int> c{t, 6};
    return int(c.total());
}
int main() {
    Stats<int>::Combo<double> pair{3, 4.0};
    return count(10) + count(1.5) + pair.total();
}
