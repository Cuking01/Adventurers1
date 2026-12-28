#include <type_traits>

struct Empty { static int ignored; };
struct Other {};
struct Policy : Empty {};
struct Data : Policy, Other { int x; };
struct Member { Empty tag; int x; };
struct Same : Empty { Empty tag; };
struct Wrapped { Empty first; };
struct Nested : Empty { Wrapped items[2]; };
struct Left : Empty {};
struct Right : Empty {};
struct Diamond : Left, Right { int x; };
struct Array : Left, Right { Empty items[2]; };
struct Occupied : Empty { int x; };
struct Repeated : Occupied, Right {};

static_assert(std::is_empty_v<Policy>);
static_assert(sizeof(Empty) == sizeof(char));
static_assert(sizeof(Data) == sizeof(int));
static_assert(sizeof(Data[5]) == 5 * sizeof(int));
static_assert(sizeof(Member) > sizeof(int));
static_assert(sizeof(Same) == 2 * sizeof(Empty));
static_assert(sizeof(Nested) >= 3 * sizeof(Empty));
static_assert(sizeof(Repeated) > sizeof(int));
static_assert(sizeof(Diamond) >= 2 * sizeof(Empty));

int main() {
    Data a[2]{};
    a[1].x = 21;
    Policy* p = &a[1];
    if (static_cast<Data*>(p) != &a[1]) return -1;
    Same s{};
    if (static_cast<const Empty*>(&s) == &s.tag) return -2;
    Nested n{};
    if (static_cast<Empty*>(&n) == &n.items[0].first) return -3;
    Diamond d{};
    Left* l = &d;
    Right* r = &d;
    if (static_cast<Empty*>(l) == static_cast<Empty*>(r)) return -4;
    Repeated b{};
    Occupied* occupied = &b;
    Right* empty = &b;
    if (static_cast<Empty*>(occupied) == static_cast<Empty*>(empty)) return -5;
    if (static_cast<Repeated*>(empty) != &b) return -6;
    Array v{};
    Right* second = &v;
    for (int i = 0; i < 2; ++i)
        if (static_cast<Empty*>(second) == &v.items[i]) return -7;
    return a[1].x;
}
