#include <utility>

template <class T> auto read(const T& x, int) -> decltype(x.get(), int{}) {
    return int(x.get());
}
template <class T> int read(const T&, double) {
    return 1;
}

template <class T> using Result = decltype(std::declval<const T&>().get());
template <class T> Result<T> query(const T& x, int) {
    return x.get();
}
template <class T> int query(const T&, double) {
    return 2;
}

struct Wrapper {
    int n;
    int get() const { return n; }
};
int main() {
    Wrapper w{6};
    return query(w, 1) + read(w, 1) + query(5, 1) + read(5, 1);
}
