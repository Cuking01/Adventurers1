#include <type_traits>
struct Base {};
struct Hidden : private Base {};
struct Left : Base {};
struct Right : Base {};
struct Ambiguous : Left, Right {};
static_assert(std::is_base_of_v<Base, Hidden> && std::is_base_of_v<Base, Ambiguous>);
static_assert(!std::is_base_of_v<Base&, Left> && !std::is_base_of_v<int, int>);
static_assert(!std::is_base_of_v<void, void> && !std::is_base_of_v<Base, Left*>);
static_assert(!std::is_aggregate_v<Hidden> && std::is_aggregate_v<Left>);
int main() {
    return std::is_base_of<Right, Ambiguous>::value;
}
