#include <type_traits>
struct Item {
    using result = int;
    int x;
};
template <class T> struct Strategy {
    int score(T t) {
        if constexpr (std::is_same_v<T, Item>) {
            using U = typename T::result;
            return U(t.x);
        } else
            return t;
    }
};
int main() {
    Strategy<int> first;
    Strategy<Item> second;
    return first.score(7) + second.score(Item{6});
}
