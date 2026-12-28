#include <concepts>
template <class T> struct Bomb {
    static_assert(sizeof(T) == 0);
    static constexpr bool bad = true;
};
template <class T>
concept HasKey = requires { typename T::Key; };
template <class T>
concept Enabled = HasKey<T> && T::enabled;
template <class T>
concept Backup = (!HasKey<T> || T::enabled) && std::same_as<T, T>;
template <class T>
concept Selected = (HasKey<T> && T::enabled) || !HasKey<T>;
template <class T>
concept Never = false && Bomb<T>::bad;
template <class T>
concept Always = true || Bomb<T>::bad;
template <class... T>
concept All = (std::integral<T> && ...);
struct Empty {};
struct On {
    using Key = int;
    static constexpr bool enabled = true;
};
struct Off {
    using Key = int;
    static constexpr bool enabled = false;
};
static_assert(!Enabled<Empty> && Enabled<On> && !Enabled<Off>);
static_assert(Backup<Empty> && Backup<On> && !Backup<Off>);
static_assert(Selected<Empty> && Selected<On> && !Selected<Off>);
static_assert(All<int, unsigned> && All<> && !All<int, double>);
static_assert(!Never<On> && Always<Off>);
int main() {
    return Selected<On> + 2 * Selected<Empty> + 4 * Selected<Off>;
}
