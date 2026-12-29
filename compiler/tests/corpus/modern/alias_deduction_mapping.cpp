#include <type_traits>

template<class T, class U> struct Pair {
    T first;
    U second;
    Pair(T x, U y) : first(x), second(y) {}
};
template<class Value, class Key> using Reordered = Pair<Key, Value>;
template<class K> struct Policy {};
template<class Key, class Compare> struct Table {
    Key value;
    Table(Key n) : value(n) {}
};
template<class X, class Op = Policy<X>> using Lookup = Table<X, Op>;
template<class T, int Code> struct Tagged {
    template<class U> Tagged(U) {}
    int value() const { return Code; }
};
template<class U> Tagged(U) -> Tagged<U, 7>;
template<class T> using Seven = Tagged<T, 7>;

namespace client {
struct Key {};
template<class U> using Entry = Pair<Key, U>;
}
int main() {
    Reordered pair(3u, true);
    Lookup items(11);
    Seven code(2u);
    client::Entry entry(client::Key{}, 21);
    static_assert(std::is_same_v<decltype(pair), Reordered<bool, unsigned>>);
    static_assert(std::is_same_v<decltype(items), Table<int, Policy<int>>>);
    static_assert(std::is_same_v<decltype(code), Seven<unsigned>>);
    static_assert(std::is_same_v<decltype(entry), client::Entry<int>>);
    return pair.first + items.value + code.value() + entry.second;
}
