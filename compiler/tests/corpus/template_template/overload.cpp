template <class T> struct Box {
    T n;
};
template <int N> struct Fixed {};
template <template <class> class C, class T> int read(C<T> n) {
    return n.n;
}
template <template <int> class C, int N> int read(C<N> n) {
    return N;
}

template <class T> struct Rule;
template <> struct Rule<int> {
    using score = int;
};
template <template <class> class C, class T> typename C<T>::score choose(T) {
    return 5;
}
template <template <class> class C> int choose(double) {
    return 2;
}

int main() {
    return read(Box<int>{4}) + read(Fixed<3>{}) + choose<Rule>(1) + choose<Rule>(true);
}
