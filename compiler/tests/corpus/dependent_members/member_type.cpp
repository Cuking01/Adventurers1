template <class T> class Policy {
    using Key = T;

  public:
    template <class U> Key score(U points);
};
template <class X> template <class Y> typename Policy<X>::Key Policy<X>::score(Y x) {
    return X(x) + 3;
}

int main() {
    return Policy<int>{}.score(4);
}
