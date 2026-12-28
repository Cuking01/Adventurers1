#include <concepts>
#include <type_traits>

struct Action { int amount; };
struct Receiver { Receiver& operator=(int); };
struct Custom {
    int operator=(const Custom&);
};
struct Transfer {
    Transfer(Transfer&&);
    Transfer& operator=(Transfer&&);
};
struct Fixed { const int slot; };

static_assert(std::assignable_from<int&, double>);
static_assert(std::is_assignable_v<Receiver&, int> && !std::assignable_from<Receiver&, int>);
static_assert(!std::assignable_from<int, int> && !std::assignable_from<int&&, int>);
static_assert(!std::assignable_from<const int&, int> && !std::assignable_from<int(&)[3], int*>);
static_assert(std::is_copy_assignable_v<Custom> && !std::assignable_from<Custom&, const Custom&>);
static_assert(!std::movable<int&> && !std::movable<void> && !std::movable<Fixed>);
static_assert(std::movable<Transfer> && !std::copyable<Transfer>);
static_assert(std::copyable<Action> && !std::copyable<int[2]>);

template<class L, class R> requires std::assignable_from<L&, R>
void save(L& lhs, R rhs) {
    lhs = rhs;
}

int main() {
    Action a{4};
    save(a, Action{11});
    return a.amount;
}
