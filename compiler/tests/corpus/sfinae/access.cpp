#include <type_traits>

template <class T, class = void> struct Tagged : std::false_type {};
template <class T> struct Tagged<T, std::void_t<typename T::tag>> : std::true_type {};

struct Token {
    using tag = int;
};
struct Public : Token {};
struct Hidden : private Token {};
class Alias {
    using tag = int;
};
class Nested {
    struct tag {};
};
class Enum {
    enum class tag {};
};
class Base {
  protected:
    typedef int tag;
};
struct Visible : Base {
    using typename Base::tag;
};
static_assert(Tagged<Public>::value);
static_assert(!Tagged<Hidden>::value);
static_assert(!Tagged<Alias>::value);
static_assert(!Tagged<Nested>::value);
static_assert(!Tagged<Enum>::value);
static_assert(!Tagged<Base>::value);
int main() {
    return Tagged<Visible>::value;
}
