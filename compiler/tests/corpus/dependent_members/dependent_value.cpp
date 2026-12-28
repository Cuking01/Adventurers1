template <class T> struct Policy {
    template <T N> int score(int);
};
template <class X> template <X M> int Policy<X>::score(int points) {
    return int(points) * M;
}

int main() {
    return Policy<int>{}.score<3>(4);
}
