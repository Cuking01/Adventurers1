#include <type_traits>
template <class T> struct Rule {
    T score;
    template <class V> constexpr Rule(V x, int offset = 2) : score(T(x) + offset) {}
};
template <class T> struct Bonus : Rule<T> {
    using Rule<T>::Rule;
    int extra = 3;
};
template <class Policy> struct Apply : Policy {
    using Policy::Policy;
};
using Hit = Apply<Bonus<int>>;
constexpr Hit a(4);
static_assert(a.score == 6 && a.extra == 3);
static_assert(std::is_constructible_v<Hit, double, int>);
static_assert(!std::is_default_constructible_v<Hit>);
int main() {
    Hit first(4.0, 3);
    Hit next = first;
    return first.score + next.score + Hit{6}.score;
}
