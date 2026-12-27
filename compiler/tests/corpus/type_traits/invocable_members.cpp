#include <functional>
struct Plan {
    int points;
    int score(int n) const { return n + points; }
    void reset(int n) { points = n; }
    int borrow() & { return points; }
    int consume() && { return points; }
};
struct Other {};
struct Cheap : Plan {};
struct Private : private Plan {};
struct Left : Plan {};
struct Right : Plan {};
struct Ambiguous : Left, Right {};
using Field = decltype(&Plan::points);
using Read = decltype(&Plan::score);
using Write = decltype(&Plan::reset);
static_assert(std::is_invocable_v<Field, Plan*>);
static_assert(std::is_invocable_v<Field, Plan&>);
static_assert(std::is_invocable_v<Field, Cheap>);
static_assert(!std::is_invocable_v<Field>);
static_assert(!std::is_invocable_v<Field, Other>);
static_assert(!std::is_invocable_v<Field, int>);
static_assert(!std::is_invocable_v<Field, Private&>);
static_assert(!std::is_invocable_v<Field, Ambiguous&>);
static_assert(!std::is_invocable_v<Field, Plan&, int>);
static_assert(std::is_same_v<std::invoke_result_t<Field, Plan>, int&&>);
static_assert(std::is_same_v<std::invoke_result_t<Field, const Cheap&>, const int&>);
static_assert(std::is_same_v<std::invoke_result_t<Field, Plan*>, int&>);
static_assert(std::is_same_v<std::invoke_result_t<Field, std::reference_wrapper<Plan>>, int&>);
static_assert(std::is_invocable_v<Read, const Plan&, int>);
static_assert(std::is_invocable_r_v<double, Read, const Cheap*, int>);
static_assert(!std::is_invocable_v<Read, Plan&>);
static_assert(!std::is_invocable_v<Read, Other&, int>);
static_assert(!std::is_invocable_v<Write, const Plan&, int>);
static_assert(std::is_invocable_v<Write, std::reference_wrapper<Cheap>, int>);
static_assert(!std::is_invocable_v<Write, std::reference_wrapper<const Cheap>, int>);
static_assert(!std::is_invocable_v<decltype(&Plan::borrow), Plan>);
static_assert(!std::is_invocable_v<decltype(&Plan::consume), Plan&>);
int main() {
    Plan p{4};
    return std::invoke(&Plan::score, p, 6);
}
