#include <type_traits>
#include <utility>

template <class T, class = void> struct HasRead : std::false_type {};
template <class T> struct HasRead<T, std::void_t<decltype(std::declval<T>().read())>> : std::true_type {};
struct Reader {
    int read() &;
};
struct Drain {
    int read() &&;
};
struct Counter {
    int read() const;
};
struct Private {
  private:
    int read();
};
struct Disabled {
    int read() = delete;
};
struct Empty {};
struct Incomplete;

static_assert(HasRead<Reader&>::value && !HasRead<Reader>::value);
static_assert(!HasRead<const Reader&>::value);
static_assert(!HasRead<Drain&>::value && HasRead<Drain>::value);
static_assert(!HasRead<Private>::value && !HasRead<Disabled>::value);
static_assert(!HasRead<int>::value && !HasRead<Empty>::value);
static_assert(!HasRead<void>::value && !HasRead<Incomplete&>::value);
int main() {
    return HasRead<const Counter&>::value;
}
