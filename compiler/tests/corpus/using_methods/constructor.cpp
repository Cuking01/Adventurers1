#include <type_traits>

struct Rule {
    int weight;
    constexpr explicit Rule(int w, int bonus = 2) : weight(w + bonus) {}
    constexpr Rule(double w) : weight(int(w)) {}
};
class Base : public Rule {
    using Rule::Rule;

  public:
    int limit = weight + 1;
};
struct Profile : Base {
    using Base::Base;
    constexpr Profile(double x) : Base(x + 5) {}
};
static_assert(std::is_constructible_v<Profile, int>);
static_assert(std::is_convertible_v<int, Base>);
static_assert(!std::is_default_constructible_v<Profile>);
constexpr Profile p(4);
static_assert(p.weight == 6 && p.limit == 7);
static_assert(Profile{3.0}.weight == 8);
int main() {
    Profile a(5, 4);
    Profile b = a;
    return b.weight + b.limit + Profile{4.0}.limit;
}
