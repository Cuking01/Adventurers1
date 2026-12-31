#include <type_traits>

struct Incomplete;
struct Plain { int i; };
struct PlainDtor { ~PlainDtor() = default; };
struct Declared { ~Declared(); };
Declared::~Declared() = default;
struct Observed { ~Observed() {} };
struct Owner { Observed slots[3]; };
struct Child : Observed {};
struct View { Observed& ref; };
struct Hidden { private: ~Hidden() = default; };
struct Protected { protected: ~Protected() = default; };
struct Open : Protected {};
struct Blocked { ~Blocked() = delete; };
struct Abstract { virtual int f() = 0; };
struct Dispatch { virtual ~Dispatch() = default; };
struct Further : Dispatch {};
union Cell { int n; Plain p; };
union WithDeleted { int n; Observed observed; };
using Fn = int(int);

static_assert(std::is_trivially_destructible_v<void*>);
static_assert(!std::is_trivially_destructible_v<void>);
static_assert(!std::is_trivially_destructible_v<Fn>);
static_assert(std::is_trivially_destructible_v<Fn&>);
static_assert(std::is_trivially_destructible_v<Incomplete&>);
static_assert(std::is_trivially_destructible_v<Blocked&&>);
static_assert(std::is_trivially_destructible_v<PlainDtor>);
static_assert(std::is_trivially_destructible_v<const Plain[3][2]>);
static_assert(!std::is_trivially_destructible_v<Plain[][2]>);
static_assert(!std::is_trivially_destructible_v<Declared>);
static_assert(!std::is_trivially_destructible_v<Owner>);
static_assert(!std::is_trivially_destructible_v<Child>);
static_assert(std::is_trivially_destructible_v<View>);
static_assert(!std::is_trivially_destructible_v<Hidden>);
static_assert(!std::is_trivially_destructible_v<Protected>);
static_assert(std::is_trivially_destructible_v<Open>);
static_assert(!std::is_trivially_destructible_v<Blocked>);
static_assert(std::is_trivially_destructible_v<Abstract>);
static_assert(!std::is_trivially_destructible_v<Dispatch>);
static_assert(!std::is_trivially_destructible_v<Further>);
static_assert(std::is_trivially_destructible_v<Cell>);
static_assert(!std::is_trivially_destructible_v<WithDeleted>);

int main() {
    return std::is_trivially_destructible<Cell>::value;
}
