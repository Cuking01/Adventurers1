#include <concepts>

template <class T>
    requires std::integral<T>
struct Slot;
template <class U>
    requires std::integral<U>
struct Slot {
    U score;
};
template <class T>
concept HasSlot = requires { typename Slot<T>; };
template <class T>
    requires std::integral<T>
using Cell = Slot<T>;
template <class T>
concept HasCell = requires { typename Cell<T>; };
template <class T>
    requires HasCell<T>
constexpr int bonus = 2;
template <class T>
concept HasBonus = requires { bonus<T>; };

template <class T> struct Rank {
    static constexpr int value = 1;
};
template <class T>
    requires std::integral<T>
struct Rank<T> {
    static constexpr int value = 2;
};
template <class T>
    requires std::signed_integral<T>
struct Rank<T> {
    static constexpr int value = 3;
};
template <class T> struct Rank<T*> {
    static constexpr int value = 4;
};
template <class T>
    requires std::integral<T>
struct Rank<T*> {
    static constexpr int value = 5;
};

static_assert(HasSlot<int> && HasCell<unsigned> && HasBonus<int>);
static_assert(!HasSlot<double> && !HasCell<double> && !HasBonus<double>);
static_assert(Rank<double>::value == 1 && Rank<unsigned>::value == 2 && Rank<int>::value == 3);
static_assert(Rank<double*>::value == 4 && Rank<int*>::value == 5);
int main() {
    Cell<int> x{8};
    return x.score * bonus<int> + Rank<int*>::value;
}
