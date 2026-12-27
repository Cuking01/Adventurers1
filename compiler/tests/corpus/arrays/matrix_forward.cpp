#include <utility>
template <class T, unsigned R, unsigned C> constexpr int read(T (&a)[R][C]) {
    return int(a[0][C - 1]);
}
template <class T, unsigned R, unsigned C> constexpr int read(T (&&a)[R][C]) {
    return int(a[R - 1][0]);
}
template <class T> constexpr int relay(T&& arg) {
    return read(std::forward<T>(arg));
}
constexpr int matrix[2][3] = {{1, 2, 3}, {4, 5, 6}};
static_assert(relay(matrix) == 3 && relay(std::move(matrix)) == 4);
int main() {
    return relay(matrix) * 10 + relay(std::move(matrix));
}
