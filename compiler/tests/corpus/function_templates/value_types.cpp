#include <type_traits>

template<unsigned Capacity> struct Queue {};
template<class> struct Gate;
template<typename T, T Capacity> struct Gate<Queue<Capacity>> {
    using Limit = T;
    static constexpr T value = Capacity;
};
template<typename T, T Length> struct Gate<int[Length]> {
    using Limit = T;
    static constexpr T value = Length;
};
template<class T, T Max> int cost(Queue<Max>*, T) { return 100; }
int cost(void*, int) { return 2; }
template<class T, T N> int score(Queue<N>*) { return int(N * 2); }
int score(void*) { return -2; }
template<class... Extra, class T, T N> T pack(Queue<N>, Extra...) { return N + sizeof...(Extra); }
template<auto Scale, decltype(Scale) N> int fee(Queue<N>) { return N * Scale; }
static_assert(std::is_same_v<Gate<Queue<3>>::Limit, unsigned>);
using Extent = Gate<int[4]>::Limit;
typedef decltype(sizeof(0)) Extent;
static_assert(std::is_same_v<Extent, decltype(sizeof(0))>);

int main() {
    Queue<3> pending;
    static_assert(std::is_same_v<decltype(pack(pending, 4, true)), unsigned>);
    return cost(&pending, 1) + score(&pending) + fee<2u>(pending)
         + Gate<Queue<3>>::value + Gate<int[4]>::value + pack(pending, 4, true);
}
