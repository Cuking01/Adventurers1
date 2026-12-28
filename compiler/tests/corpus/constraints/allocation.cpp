#include <type_traits>

template <class T>
concept Allocate = requires { ::new T; };
template <class T>
concept Empty = requires { new T{}; };
template <class T>
concept WithScore = requires { new T(3); };
template <class T>
concept Team = requires { new T[2]{3, 4}; };
template <class T>
concept Release = requires(T* p) {
    delete p;
    delete[] p;
};

struct Slot {
    int cost;
};
struct Initialized {
    int cost = 0;
};
struct Policy {
    Policy();
    int state;
};
struct Cost {
    Cost() = delete;
    Cost(int);
};
struct Hidden {
  private:
    Hidden();
};
struct Immortal {
    ~Immortal() = delete;
};
struct Abstract {
    virtual void f() = 0;
};
using Fn = void(int);

static_assert(Allocate<int> && !Allocate<const int> && Empty<const int>);
static_assert(!Allocate<Fn> && !Allocate<void> && !Allocate<int&>);
static_assert(Allocate<int[3]> && !Allocate<const int[3]>);
static_assert(Allocate<Slot> && !Allocate<const Slot>);
static_assert(Allocate<const Initialized> && Allocate<const Policy>);
static_assert(!Allocate<Hidden> && !Allocate<Abstract> && !Allocate<Cost>);
static_assert(WithScore<Cost> && Team<Cost> && !WithScore<int*>);
static_assert(Release<int> && !Release<Fn>);
static_assert(Allocate<Immortal> && !Release<Immortal>);
static_assert(std::is_same_v<decltype(new int(1)), int*>);

int events;
struct Tracker {
    Tracker() { ++events; }
};
int main() {
    static_assert(Allocate<Tracker>);
    using P = decltype(new Tracker);
    static_assert(std::is_same_v<P, Tracker*>);
    return events;
}
