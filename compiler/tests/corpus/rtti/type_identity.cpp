#include <typeinfo>
#include <type_traits>

struct Incomplete;
struct Pair { int x, y; };
struct Other { int x, y; };
template<class T, int N> struct Tag {};
enum class State { idle };
using Number = const int&;
using Callback = int(int);
int f(int x) { return x; }
int unused();
extern int count;
constexpr auto* first = &typeid(int);
static_assert(std::is_same_v<decltype(typeid(int)), const std::type_info&>);

template<class T>
bool same(const std::type_info& query) { return typeid(T) == query; }

int main() {
    int hits = 0;
    int values[3]{};
    const Pair pair{};
    if (typeid(++hits) != typeid(unused()) || hits != 0) return 1;
    if (typeid(count) != typeid(Number) || *first != typeid(int&&)) return 2;
    if (typeid(const int*) == typeid(int*) || typeid(int* const) != typeid(int*)) return 3;
    if (typeid(values) != typeid(const int[3]) || typeid(values) == typeid(int[2])) return 4;
    if (typeid("ok") != typeid(char[3]) || typeid(f) != typeid(Callback)) return 5;
    if (typeid(f) == typeid(&f) || typeid(void) == typeid(nullptr)) return 6;
    if (typeid(State::idle) == typeid(int) || typeid(pair) == typeid(Other)) return 7;
    if (!same<Pair>(typeid(pair)) || !same<Incomplete*>(typeid(Incomplete*))) return 8;
    if (same<Tag<int, 2>>(typeid(Tag<int, 3>))) return 9;
    if (!same<Tag<const Pair, 4>>(typeid(Tag<const Pair, 4>))) return 10;
    if (typeid(int(int)) != typeid(Callback) || typeid(int()) == typeid(int)) return 11;
    if (typeid(int(7)) != typeid(int)) return 12;
    return 42;
}
