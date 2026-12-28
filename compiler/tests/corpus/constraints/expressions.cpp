#include <type_traits>
#include <utility>

template <class T>
constexpr bool canMove = requires(T& it, const T& last) {
    typename T::value_type;
    ++it;
    *it;
    { it != last };
    requires std::is_same_v<decltype(++it), T&>;
};
struct Forward {
    using value_type = int;
    Forward& operator++();
    int& operator*();
    bool operator!=(const Forward&) const;
};
struct Wrong {
    using value_type = int;
    Wrong operator++();
    int& operator*();
    bool operator!=(const Wrong&) const;
};
struct NoStep {
    using value_type = int;
    int& operator*();
    bool operator!=(const NoStep&) const;
};
static_assert(canMove<Forward>);
static_assert(!canMove<Wrong> && !canMove<NoStep> && !canMove<int>);
static_assert(requires(const int* first) {
    *first;
    { ++first };
});
template <class T> constexpr bool canCall = requires(T f) { f(3); };
int call(int) {
    return 3;
}
int main() {
    return int(canCall<decltype(&call)>) + 2 * canMove<Forward> + 4 * canCall<int>;
}
