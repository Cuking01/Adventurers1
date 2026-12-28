template <class T> struct Policy {
    template <class U> int operator()(U x) const;
};
template <class X> template <class V> int Policy<X>::operator()(V points) const {
    return int(points) + 2;
}

int main() {
    return Policy<int>{}(4);
}
