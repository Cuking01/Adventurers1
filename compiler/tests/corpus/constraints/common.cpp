#include <concepts>
#include <type_traits>

template<class... T> concept Related = requires { typename std::common_reference<T...>::type; };
struct Base { int n; };
struct Derived : Base {};
struct Private : private Base {};
using Row = int[3];
using Short = int[2];

static_assert(!Related<> && !Related<int, int*, double>);
static_assert(std::same_as<std::common_reference_t<const Row>, const Row>);
static_assert(std::same_as<std::common_reference_t<Row&, const Row&>, const Row&>);
static_assert(std::same_as<std::common_reference_t<Row&&, Row&>, const Row&>);
static_assert(std::same_as<std::common_reference_t<Row&, Short&>, int*>);
static_assert(!Related<Private&, Base&>);
static_assert(std::same_as<std::common_reference_t<Derived, const Base&>, const Base>);
static_assert(std::same_as<std::common_reference_t<Derived&, Base&>, Base&>);
static_assert(std::same_as<std::common_reference_t<const Derived&&, Base&&>, const Base&&>);
static_assert(std::same_as<std::common_reference_t<Derived&&, Base&>, const Base&>);
static_assert(std::same_as<std::common_reference_t<int&, int>, int>);
static_assert(std::same_as<std::common_reference_t<int&, const int&, int&>, const int&>);
static_assert(std::common_reference_with<int&, const int&> && std::common_with<int, double>);
static_assert(std::common_reference_with<std::nullptr_t, std::nullptr_t>);
static_assert(!std::common_reference_with<int*, double*> && !std::common_with<void, int>);
static_assert(std::equality_comparable_with<int, double>);
static_assert(std::totally_ordered_with<int*, const int*>);
static_assert(!std::equality_comparable_with<int*, int>);

template<class A, class B> requires std::common_reference_with<A&, B&>
std::common_reference_t<A&, B&> select(bool left, A& a, B& b) {
    if (left) return a;
    return b;
}

int main() {
    Row a{1, 2, 3};
    Row b{4, 5, 6};
    select(false, a, b)[1] += 7;
    return b[1];
}
