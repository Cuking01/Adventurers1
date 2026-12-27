template <class T> struct Info {};
template <class T> using Element = typename Info<T>::type;
template <class T> struct Wrapper {
    T value;
};
struct Handler {
    template <class T> int run(T x) const {
        using Value = Element<T>;
        return Value(x.value);
    }
    template <class T> int run(Wrapper<T> w) const { return w.value + 1; }
};
int main() {
    return Handler{}.run(Wrapper<int>{7});
}
