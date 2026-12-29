template<class T> T& sample();
template<class T> struct Cursor {
    T value;
    T& operator*() { return value; }
};
template<class I> struct Proxy {
    using Ref = decltype(*sample<I>());
    Ref read() { return *position; }
    I position;
};
int main() {
    Proxy<Cursor<int>> p{{42}};
    return p.read();
}
