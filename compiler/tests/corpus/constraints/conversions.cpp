#include <type_traits>

struct Setter {
    int& operator=(int);
};
struct Proxy {
    int value;
    constexpr operator int&() { return value; }
};
template <class T>
constexpr bool assignment = requires(T& t) {
    t = 1;
    requires std::is_same_v<decltype(t = 1), int&>;
};
template <class T> constexpr bool acceptsReal = requires { T{1.5}; };
struct Count {
    int value;
};
struct Amount {
    double value;
};
struct Limit {
    explicit Limit(int);
};

static_assert(assignment<int> && assignment<Setter>);
static_assert(!assignment<const int> && !assignment<int*>);
static_assert(acceptsReal<double> && acceptsReal<Amount>);
static_assert(!acceptsReal<int> && !acceptsReal<Count> && !acceptsReal<Limit>);

constexpr int run() {
    Proxy p{3};
    p += 2;
    int a[2] = {1, 4};
    int* ptr = +a;
    return ptr[1] * 10 + p.value;
}
static_assert(run() == 45);
int main() {
    return run();
}
