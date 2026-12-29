#include <type_traits>

struct Item {
    int x;
    explicit constexpr Item(int n) : x(n) {}
};
union Value {
    Item item;
    int code;
    explicit constexpr Value(int n) : item(n) {}
};
constexpr int score() {
    Value first{1};
    Value second{7};
    Value third = second;
    first = third;
    return first.item.x;
}
static_assert(score() == 7);
static_assert(std::is_copy_constructible_v<Value>);
static_assert(std::is_copy_assignable_v<Value>);

struct Ref { int& id; };
union View {
    Ref alias;
    int code;
    explicit View(int& n) : alias{n} {}
};
static_assert(std::is_copy_constructible_v<View>);
static_assert(!std::is_copy_assignable_v<View>);

struct NeedsDefault {
    int field = 3;
};
union Init {
    NeedsDefault object;
    int code = 9;
};

int main() {
    int n = 5;
    View alias{n};
    View other = alias;
    other.alias.id += 3;
    Init init;
    if (n != 8 || init.code != 9) return 1;
    return score() + n + init.code * 3;
}
