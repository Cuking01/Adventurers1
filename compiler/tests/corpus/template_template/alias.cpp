namespace combat {
template <class L, class R> struct Pair {
    L left;
    R right;
};
} // namespace combat
template <class T> using Score = combat::Pair<int, T>;
template <class V> using Pointer = V*;
template <class V> using Identity = V;

template <template <class> class Make, class T> using Apply = Make<T>;
template <template <class> class Make, class T> int detail(const Make<T>& p) {
    return p.left + int(p.right);
}
template <template <class> class Make, class T> int read(Make<T> p) {
    return *p;
}
template <template <class> class Make, class T> int number(Make<T> n) {
    return int(n);
}

int main() {
    Apply<Score, double> s{4, 5.0};
    Apply<Pointer, int> p = &s.left;
    return detail<Score>(s) + read<Pointer>(p) + number<Identity>(3);
}
