#include <type_traits>

int main() {
    int count = 3;
    auto peek = [count] { return count; };
    using Closure = decltype(peek);
    static_assert(!std::is_copy_assignable_v<Closure>);
    static_assert(!std::is_move_assignable_v<Closure>);
    auto copy = peek;
    return copy();
}
