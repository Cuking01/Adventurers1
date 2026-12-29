#include <type_traits>

struct ReadRange {};
template<class T> struct Table {
    static_assert(!std::is_array_v<T>);
    int result;
    constexpr Table(unsigned count, const T& item) : result(count * item) {}
    template<class Range>
    constexpr Table(ReadRange, Range&& data) : result(data[0] + data[1]) {}
};

template<class Range> Table(ReadRange, Range&&) -> Table<int>;

int main() {
    int data[2]{7, 17};
    // The (unsigned, const T&) candidate suggests Table<int[2]>, but
    // ReadRange cannot convert to unsigned. Only complete the winner.
    Table input(ReadRange{}, data);
    Table repeated(3u, 6);
    static_assert(std::is_same_v<decltype(input), Table<int>>);
    return input.result + repeated.result;
}
