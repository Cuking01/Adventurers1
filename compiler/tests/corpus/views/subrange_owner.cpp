#include <array>
#include <iterator>
#include <ranges>
#include <span>
#include <type_traits>
using A = std::array<int, 4>;
using S = std::ranges::subrange<A::iterator>;
using Shared = std::ranges::subrange<std::span<int>::iterator>;
static_assert(!std::is_constructible_v<S, A>);
static_assert(std::is_constructible_v<S, A&>);
static_assert(!std::is_constructible_v<S, const A&>);
static_assert(std::is_constructible_v<Shared, std::span<int>>);
constexpr int run() {
    A a{2, 7, 5, 9};
    std::ranges::subrange input(a);
    auto two = input.next(2);
    if (two.data() != a.data() + 2 || two.front() != 5) return -1;
    auto three = two.prev();
    three[0] += 1;
    int v[] = {1, 3, 5};
    auto rest = std::ranges::subrange(v);
    auto slice = std::ranges::subrange(std::span<int>(a).subspan(2));
    return input[1] * 100 + slice.back() * 10 + rest.size();
}
static_assert(run() == 893);
int main() {
#if REJECT_CASE == 1
    std::ranges::subrange wrong(A{1, 2, 3, 4});
    return wrong.front();
#elif REJECT_CASE == 2
    const A team{1, 2, 3, 4};
    S wrong(team);
    return wrong.front();
#else
    return run();
#endif
}
