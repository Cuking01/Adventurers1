#include <type_traits>
union Slot;
static_assert(std::is_union_v<Slot> && !std::is_class_v<Slot>);
union Slot {
    int index;
    int target;
    double fraction;
    int range[4];
    int sum() const { return range[0] + range[3]; }
};
union None {};
static_assert(!std::is_empty_v<None>);
static_assert(!std::is_base_of_v<Slot, Slot>);
static_assert(std::is_aggregate_v<Slot> && std::is_union_v<const Slot>);
static_assert(sizeof(Slot) == sizeof(int[4]));
#ifdef __ADVCC__
// Same-offset union members compare equal in the VM member pointer ABI.
// Clang 18 disagrees with GCC in constant expressions for this case.
static_assert(&Slot::index == &Slot::target);
#endif
static_assert(std::is_copy_assignable_v<Slot> && std::is_copy_constructible_v<Slot>);

int main() {
    union Slot src {
        11
    };
    if (&src.index != &src.target) return -1;
    src.range[0] = 12;
    src.range[3] = 14;
    Slot copy = src;
    copy.range[3] += 13;
    if (src.sum() != 26) return -2;
    src = copy;
    int a = src.sum();
    src.fraction = 3.75;
    copy = src;
    return a * 10 + int(copy.fraction * 4);
}
