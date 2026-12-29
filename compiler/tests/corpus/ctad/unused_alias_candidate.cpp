#include <type_traits>

struct ReadTag {};
template<class T> class Column {
    static_assert(!std::is_array_v<T>);
    using Size = unsigned;
    using Element = T;
    typedef Element Value;
public:
    int total;
    constexpr Column(Size n, const Value& value) : total(n * value) {}
    template<class Range>
    constexpr Column(ReadTag, Range&& values) : total(values[0] + values[1]) {}
};
template<class Range> Column(ReadTag, Range&&) -> Column<int>;

int main() {
    int source[]{3, 5};
    Column data(ReadTag{}, source);
    Column count(2u, 17);
    static_assert(std::is_same_v<decltype(data), Column<int>>);
    return data.total + count.total;
}
