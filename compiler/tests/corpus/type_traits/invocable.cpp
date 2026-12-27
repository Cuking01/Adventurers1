#include <type_traits>

int& select(int&, double);
void finish();
struct Visit {
    int operator()(int&) &;
    void operator()(int) const&&;
    bool operator()(double*) = delete;
};
struct Probe {
    template <class T> auto operator()(T v) const -> decltype(v.value());
};
struct Value {
    double value() const;
};
struct Private {
  private:
    int operator()() const;
};
using Fn = decltype(select);
static_assert(std::is_invocable_v<Fn, int&, int>);
static_assert(std::is_invocable_v<Fn*, int&, double>);
static_assert(std::is_same_v<std::invoke_result_t<Fn&, int&, double>, int&>);
static_assert(!std::is_invocable_v<Fn*, const int&, double>);
static_assert(!std::is_invocable_v<Fn, int&>);
static_assert(!std::is_invocable_v<Fn, int&, int, int>);
static_assert(std::is_invocable_r_v<void, Fn, int&, double>);
static_assert(std::is_invocable_r_v<int&, Fn, int&, int>);
static_assert(!std::is_invocable_r_v<double&, Fn, int&, int>);
static_assert(std::is_same_v<std::invoke_result_t<decltype(finish)>, void>);
static_assert(!std::is_invocable_r_v<int, decltype(finish)>);
static_assert(std::is_invocable_v<Visit&, int&>);
static_assert(!std::is_invocable_v<Visit&, double*>);
static_assert(std::is_same_v<std::invoke_result_t<Visit, int>, void>);
static_assert(!std::is_invocable_v<Private>);
static_assert(!std::is_invocable_v<void>);
static_assert(!std::is_invocable_v<int>);
static_assert(std::is_invocable_v<Probe, Value>);
static_assert(!std::is_invocable_v<Probe, int>);
int main() {
    auto add = [](int n) { return n + 2; };
    static_assert(std::is_invocable_v<decltype(add), int>);
    return add(4);
}
