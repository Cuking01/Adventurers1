#include <initializer_list>
using Row = std::initializer_list<int>;
struct X {
    int b;
    int a;
    Row row;
};
struct Y {
    int c;
    int a;
    Row row;
};
constexpr int get(int) {
    return 9;
}
constexpr int get(const X& v) {
    return v.b + v.a * 10 + int(v.row.size());
}
constexpr int get(const Y& v) {
    return v.c + v.a * 20 + int(v.row.size());
}
static_assert(get({.b = 4}) == 4 && get({.c = 3, .a = 2, .row = {4, 5}}) == 45);
int main() {
    return get({.b = 4}) * 100 + get({.c = 3, .a = 2, .row = {4, 5}});
}
