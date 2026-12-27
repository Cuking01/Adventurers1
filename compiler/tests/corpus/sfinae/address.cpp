#include <type_traits>

template <class T, class = void> struct Slot : std::false_type {};
template <class T> struct Slot<T, std::void_t<decltype(&T::score)>> : std::true_type {};

struct Record {
    int score;
};
struct Reference {
    int& score;
};
struct Hidden {
  private:
    int score;
};
struct Derived : Record {};
struct Private : private Record {};
struct Other : Record {};
struct Diamond : Derived, Other {};
struct Method {
    int score();
};
struct Mixed : Record, Method {};
struct Shadow : Method {
    int score;
};
struct Missing {};

static_assert(Slot<Record>::value && Slot<Derived>::value);
static_assert(std::is_same_v<decltype(&Derived::score), int Record::*>);
static_assert(!Slot<Reference>::value && !Slot<Hidden>::value);
static_assert(!Slot<Private>::value && !Slot<Diamond>::value);
static_assert(!Slot<Mixed>::value && !Slot<Missing>::value);
static_assert(Slot<Shadow>::value && !Slot<int>::value);
int main() {
    Derived d{{21}};
    auto field = &Derived::score;
    return d.*field;
}
