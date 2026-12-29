#include <tuple>

int trace;
struct Row {
    int x, y;
    template <std::size_t I> int& get() & {
        trace = trace * 10 + int(I) + 1;
        return I == 0 ? y : x;
    }
    template <std::size_t I> int get() && {
        trace = trace * 10 + int(I) + 3;
        return I == 0 ? x + 10 : y + 20;
    }
};
namespace std {
template <> struct tuple_size<Row> : integral_constant<size_t, 2> {};
template <size_t I> struct tuple_element<I, Row> {
    using type = int;
};
} // namespace std

Row row{3, 7};
auto& [a, b] = row;
auto [c, d] = row;
int earlier = trace;
int* saved = &c;
int read() {
    return a + b + c + d;
}
int main() {
    if (earlier != 1234 || &a != &row.y || &b != &row.x || *saved != 13) return -1;
    int old = read();
    ++a;
    b += 2;
    *saved += 3;
    d += 4;
    int next = read();
    if (trace != earlier || &c != saved || next != old + 10) return -2;
    return trace + next;
}
