template <class T> class Policy {
    template <class U> int score(U x) const;

  public:
    int total() { return score(3); }
};
template <class X> template <class V> int Policy<X>::score(V points) const {
    return int(points) + 2;
}

int main() {
    return Policy<int>{}.total();
}
