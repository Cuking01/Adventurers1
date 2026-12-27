#include <type_traits>
#include <utility>

template <class T, class = void> struct TakesInt : std::false_type {};
template <class T> struct TakesInt<T, std::void_t<decltype(std::declval<T&>().take(1))>> : std::true_type {};
struct Match {
    void take(int);
    void take(const char*);
};
struct Ambiguous {
    void take(unsigned);
    void take(double);
};
struct Wrong {
    void take(const int*);
};
struct Count {
    void take(int, int);
};
struct Data {
    int take;
};
static_assert(!TakesInt<Ambiguous>::value);
static_assert(!TakesInt<Wrong>::value);
static_assert(!TakesInt<Count>::value);
static_assert(!TakesInt<Data>::value);
int main() {
    return TakesInt<Match>::value;
}
