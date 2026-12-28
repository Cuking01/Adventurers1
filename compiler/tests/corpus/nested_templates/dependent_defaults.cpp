#include <type_traits>

template <class T, int N> struct Inventory {
    template <class Key, class Amount = T, int Count = N + 1> struct Batch;
};
// The name T in Batch's default comes from the original outer head,
// even though the definition now uses T for its first inner parameter.
template <class Key, int Size> template <class T, class V, int Limit> struct Inventory<Key, Size>::Batch {
    T index;
    V values[Limit];
    constexpr V last() const { return values[Limit - 1]; }
};
using Set = Inventory<int, 2>::Batch<char>;
static_assert(std::is_same_v<Set, Inventory<int, 2>::Batch<char, int, 3>>);
constexpr Set initial{'x', {3, 5, 7}};
static_assert(initial.last() == 7);
int main() {
    Inventory<double, 1>::Batch<int> next{2, {2.5, 6.5}};
    return initial.last() + int(next.last()) + next.index;
}
