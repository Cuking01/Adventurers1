#include <array>

using Pair = std::array<int, 2>;
constexpr const int* address(const int& v) {
    return &v;
}
constexpr const int& first(const int* p) {
    return *p;
}
constexpr int read(const int* p) {
    const int& x = *p;
    return x;
}
static_assert(*address(7) == 7);
static_assert(read(Pair{5, 6}.data()) == 5);
static_assert(first(Pair{3, 4}.data()) == 3);
int main() {
    return read(Pair{4, 8}.data()) + *address(3);
}
