template <class T> struct Policy {
    template <class U> static int score(U x);
};
auto ptr = &Policy<int>::score<double>;
template <class X> template <class V> int Policy<X>::score(V points) {
    return int(points) + 2;
}

int main() {
    return ptr(4.5);
}
