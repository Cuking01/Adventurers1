template <class T> struct Pair {
    T a, b;
};
template <class T> struct Score {
    template <class U> using Rebind = Pair<U>;
    using value_type = T;
    Rebind<T> first(T start) { return {start, start + 1}; }
};
template <class S> int rank(const S& value) {
    typename S::template Rebind<int> result{1, 2};
    return result.a * 10 + result.b;
}
int main() {
    Score<int> s;
    Score<int>::Rebind<double> points{4, 5};
    return rank(s) + s.first(3).b + int(points.b);
}
