#include <tuple>

struct Coordinate {
    int x, y;
    template<std::size_t I> int& get() { return I ? y : x; }
};

template<> struct std::tuple_size<Coordinate> { static const int value = 1 + 1; };
template<std::size_t I> struct std::tuple_element<I, Coordinate> { using type = int; };

int calls;
int mark() { ++calls; return 7; }
struct Counter {
    static const unsigned size = std::tuple_size<Coordinate>::value + 1;
    inline static const int marker = mark();
};

static_assert(Counter::size == 3);
int main() {
    Coordinate point{12, 15};
    auto& [left, right] = point;
    left += Counter::size;
    right += left;
    if (calls != 1) return 1;
    return Counter::marker + right + 5;
}
