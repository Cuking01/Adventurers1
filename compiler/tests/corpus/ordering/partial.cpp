template <class A, class B> struct Result {
    static constexpr int rank = 1;
};
template <class T, class U> struct Result<T*, U*> {
    static constexpr int rank = 2;
};
template <class T> struct Result<T*, T*> {
    static constexpr int rank = 3;
};
template <class T> struct Result<T*, const T*> {
    static constexpr int rank = 4;
};
int main() {
    return Result<int, int>::rank + 10 * Result<int*, double*>::rank + 100 * Result<int*, int*>::rank +
           1000 * Result<int*, const int*>::rank;
}
