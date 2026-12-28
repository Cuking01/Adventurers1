#include <concepts>
#include <type_traits>
template <class T> struct Cell {
    int value;
    constexpr Cell(int x) : value(x) {}
    constexpr Cell(const Cell&)
        requires std::integral<T>
    = default;
    constexpr Cell& operator=(const Cell&)
        requires std::integral<T>
    = default;
};
template <class T> struct Count {
    int x;
    constexpr Count(int n) : x(n) {}
    constexpr Count(const Count& a) : x(a.x + 1) {}
    constexpr Count(const Count& a)
        requires std::signed_integral<T>
        : x(a.x + 2) {}
    constexpr Count& operator=(const Count& a) {
        x = a.x + 1;
        return *this;
    }
    constexpr Count& operator=(const Count& a)
        requires std::signed_integral<T>
    {
        x = a.x + 2;
        return *this;
    }
};
static_assert(std::is_copy_constructible_v<Cell<int>> && std::is_copy_assignable_v<Cell<int>>);
static_assert(!std::is_copy_constructible_v<Cell<double>> && !std::is_copy_assignable_v<Cell<double>>);
static_assert(!std::is_move_assignable_v<Cell<double>> && !std::is_move_constructible_v<Cell<double>>);
static_assert(Count<int>{2}.x == 2);
template <class T> constexpr int test() {
    Count<T> x{4};
    Count<T> y = x;
    x = y;
    return x.x;
}
static_assert(test<int>() == 8 && test<unsigned>() == 6);
int main() {
    Cell<int> a{5};
    Cell<int> b = a;
    a = b;
    return a.value + test<int>() + test<double>();
}
