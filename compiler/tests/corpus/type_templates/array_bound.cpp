template <class T> struct Shape {
    static constexpr int rank = 0;
    static constexpr int extent = -1;
};
template <class T> struct Shape<T[]> {
    static constexpr int rank = 1 + Shape<T>::rank;
    static constexpr int extent = 0;
    using Element = T;
};
template <class T, unsigned N> struct Shape<T[N]> {
    static constexpr int rank = 1 + Shape<T>::rank;
    static constexpr int extent = N;
    using Element = T;
};
using Open = const int[][3];
using Fixed = char[2][4];
static_assert(Shape<Open>::rank == 2);
static_assert(Shape<Open>::extent == 0);
static_assert(Shape<Fixed>::extent == 2);
static_assert(Shape<Fixed>::rank == 2);
using Row = typename Shape<Open>::Element;
static_assert(Shape<Row>::extent == 3);
int main() {
    return 100 * Shape<int[]>::rank + 10 * Shape<int[2]>::extent + Shape<Fixed>::rank;
}
