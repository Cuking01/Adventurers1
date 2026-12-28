template <class... T> struct Policy {
    template <class... U> int score(U...);
};
template <class... X> template <class... V> int Policy<X...>::score(V... points) {
    return (0 + ... + points) + sizeof...(X);
}

int main() {
    return Policy<int, double>{}.score(4, 2);
}
