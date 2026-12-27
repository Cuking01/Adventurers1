#include <type_traits>
#include <utility>

struct Provider {
    Provider() = delete;
    template <class T> int lookup() { return T::needs_a_definition; }
};
struct Empty {};
template <class T, class = void> struct Supports : std::false_type {};
template <class T>
struct Supports<T, std::void_t<decltype(std::declval<T&>().template lookup<int>())>> : std::true_type {};

static_assert(Supports<Provider>::value && !Supports<Empty>::value);
int main() {
    return Supports<Provider>::value;
}
