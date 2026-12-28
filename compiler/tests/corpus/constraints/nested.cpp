template <class T> struct Trigger {
    static_assert(sizeof(T) == 0);
    using missing = int;
};
template <class T>
constexpr bool probe = requires(T v) {
    typename T::Key;
    requires(T::enabled > 0);
    typename Trigger<T>::missing;
};
struct Disabled {
    using Key = int;
    static constexpr int enabled = 0;
};
struct Unknown {};
static_assert(!probe<Unknown> && !probe<Disabled>);
template <class T>
constexpr bool nested = requires(T& x) {
    requires requires { x.id; };
    x.id + 1;
};
struct Good {
    int id;
};
static_assert(nested<Good> && !nested<int>);
int main() {
    return nested<Good>;
}
