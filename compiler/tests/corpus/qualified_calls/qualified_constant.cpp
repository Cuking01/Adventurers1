template <class T> class Policy {
    template <class U> static constexpr int score(U);

  public:
    static constexpr int cap = Policy<T>::score(4);
};
template <class X> template <class V> constexpr int Policy<X>::score(V n) {
    return int(n) + 1;
}
int main() {
    return Policy<int>::cap;
}
