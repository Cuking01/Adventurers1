template<class T> T& sample();
template<class T> struct Reader {
    T value;
    T get(int n) { return value + n; }
    double get(double) { return 0.0; }
};
template<class I> struct Cache {
    using Result = decltype(sample<I>().get(2));
    Result read() { return source.get(2); }
    I source;
};
int main() {
    Cache<Reader<int>> value{{40}};
    return value.read();
}
