template <class T> struct Tag {
    static constexpr int n = 0;
};
template <class T, unsigned N> struct Tag<T[N]> {
    static constexpr int n = 1;
};
template <class T, unsigned N> struct Tag<T* [N]> { static constexpr int n = 2; };
template <class T, unsigned N> struct Tag<T (*)[N]> {
    static constexpr int n = 3;
};
int main() {
    return Tag<int[3]>::n * 100 + Tag<int* [3]>::n * 10 + Tag<int(*)[3]>::n;
}
