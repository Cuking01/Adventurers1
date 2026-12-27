#include <type_traits>
#include <utility>

struct Slot {
    Slot() = delete;
    int inspect() const;
};

static_assert(std::is_same_v<decltype(std::declval<Slot>()), Slot&&>);
static_assert(std::is_same_v<decltype(std::declval<Slot&>()), Slot&>);
static_assert(std::is_same_v<decltype(std::declval<const Slot&>().inspect()), int>);
static_assert(std::is_same_v<decltype(std::declval<void>()), void>);

int main() {
#if REJECT_CASE == 1
    return std::declval<int>();
#elif REJECT_CASE == 2
    std::declval<void>();
#elif REJECT_CASE == 3
    Slot& s = std::declval<Slot&>();
    (void)s;
#endif
    return 7;
}
