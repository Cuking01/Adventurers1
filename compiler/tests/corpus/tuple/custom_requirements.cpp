#include <tuple>
#ifndef REJECT_CASE
#define REJECT_CASE 0
#endif

namespace rules {
struct Choice {
    int slot;
#if REJECT_CASE == 1
  private:
    template <std::size_t> int& get() { return slot; }
#elif REJECT_CASE == 2
    template <std::size_t> int& get() = delete;
#elif REJECT_CASE == 3
    template <std::size_t> int get() && { return slot; }
#elif REJECT_CASE == 4
    template <std::size_t> const int& get() { return slot; }
#elif REJECT_CASE != 5
    template <std::size_t> int& get() { return slot; }
#endif
};
} // namespace rules
template <std::size_t> int& get(rules::Choice& c) {
    return c.slot;
}
namespace std {
template <> struct tuple_size<rules::Choice> : integral_constant<size_t, 1> {};
#if REJECT_CASE != 6
template <> struct tuple_element<0, rules::Choice> {
#if REJECT_CASE == 7
  private:
#endif
    using type = int;
};
#endif
} // namespace std

int main() {
    rules::Choice choice{4};
#if REJECT_CASE == 8
    auto& [a, b] = choice;
    return a + b;
#elif REJECT_CASE == 9
    const auto&& [slot] = choice;
    return slot;
#else
    auto& [slot] = choice;
    slot += 5;
    return choice.slot;
#endif
}
