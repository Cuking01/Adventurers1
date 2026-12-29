#include <type_traits>
namespace deck {
template<class T, int N, bool Fixed>
struct Storage {
    T value;
    Storage(T v) : value(v) {}
    constexpr int score() const { return value * N + Fixed; }
};
template<class Item>
using Slot = Storage<Item, 2, false>;
}
template<class A, class B> struct Pair {
    A key;
    B value;
    Pair(A x, B y) : key(x), value(y) {}
};
template<class T> using Code = Pair<unsigned, T>;

int main() {
    deck::Slot start(19);
    deck::Slot duplicate = start;
    Code extra(2, 4);
    static_assert(std::is_same_v<decltype(duplicate), deck::Slot<int>>);
    static_assert(std::is_same_v<decltype(extra), Pair<unsigned, int>>);
    return duplicate.score() + extra.value;
}
