#include <type_traits>
#include <utility>

template <class T, class = void> struct Prefix : std::false_type {};
template <class T> struct Prefix<T, std::void_t<decltype(--std::declval<T>())>> : std::true_type {};
template <class T, class = void> struct Postfix : std::false_type {};
template <class T> struct Postfix<T, std::void_t<decltype(std::declval<T>()++)>> : std::true_type {};

struct Forward {
    Forward& operator++();
};
struct Back {
    Back& operator--();
};
struct Value {
    operator int() const;
};
struct ReadOnly {
    operator const int&() const;
};
struct Hidden {
  private:
    Hidden& operator--();
};
struct Missing;
enum Kind { fast, slow };
using Callback = int (*)();
using Table = int[4];

static_assert(!Prefix<Forward&>::value && !Postfix<Forward&>::value);
static_assert(Prefix<Back&>::value && !Postfix<Back&>::value);
static_assert(!Prefix<Value&>::value && !Prefix<ReadOnly&>::value);
static_assert(!Prefix<Hidden&>::value);
static_assert(Prefix<int&>::value && Postfix<double&>::value);
static_assert(!Prefix<int>::value && !Postfix<int&&>::value);
static_assert(!Prefix<const int&>::value && !Postfix<const char&>::value);
static_assert(!Prefix<Kind&>::value && !Postfix<bool&>::value);
static_assert(!Prefix<Table&>::value && !Prefix<Callback&>::value);
static_assert(!Prefix<Missing*&>::value && !Prefix<void*&>::value);
static_assert(Prefix<const int*&>::value && Postfix<Table*&>::value);
static_assert(std::is_same_v<decltype(--std::declval<int&>()), int&>);
static_assert(std::is_same_v<decltype(std::declval<int&>()++), int>);
static_assert(std::is_same_v<decltype(std::declval<const int*&>()--), const int*>);

int main() {
    return Prefix<int*&>::value + 2 * Postfix<char&>::value;
}
