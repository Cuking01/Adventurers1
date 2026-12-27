#include <type_traits>
struct Item {
    int n;
};
struct ReadOnly {
    const int n;
};
struct Alias {
    int& n;
};
struct Token {
    Token& operator=(const Token&) = delete;
    Token& operator=(Token&&);
};
struct Owner {
    Token elements[2];
};
struct Restricted {
  private:
    Restricted& operator=(const Restricted&);
};
struct Typed {
    Typed& operator=(int) &;
    Typed& operator=(double*) = delete;
};
struct Template {
    template <class T> Template& operator=(T*);
};
struct Handle {
    explicit operator int() const;
};
struct Scalar {
    operator int() const;
};
static_assert(std::is_assignable_v<int&, double>);
static_assert(!std::is_assignable_v<int, int>);
static_assert(!std::is_assignable_v<const int&, int>);
static_assert(!std::is_assignable_v<int&, Handle>);
static_assert(std::is_assignable_v<int&, Scalar>);
static_assert(!std::is_move_assignable_v<int[3]>);
static_assert(!std::is_copy_assignable_v<void>);
static_assert(std::is_copy_assignable_v<int&>);
static_assert(std::is_copy_assignable_v<Item>);
static_assert(std::is_assignable_v<Item, const Item&>);
static_assert(!std::is_move_assignable_v<ReadOnly>);
static_assert(!std::is_copy_assignable_v<Alias>);
static_assert(!std::is_copy_assignable_v<Token>);
static_assert(std::is_move_assignable_v<Token>);
static_assert(std::is_move_assignable_v<Owner>);
static_assert(!std::is_copy_assignable_v<Owner>);
static_assert(!std::is_copy_assignable_v<Restricted>);
static_assert(std::is_assignable_v<Typed&, int>);
static_assert(!std::is_assignable_v<Typed, int>);
static_assert(!std::is_assignable_v<Typed&, double*>);
static_assert(std::is_assignable_v<Template&, int*>);
static_assert(!std::is_assignable_v<Template&, int>);
int main() {
    Item a{7}, b{9};
    if constexpr (std::is_copy_assignable_v<Item>) a = b;
    return a.n;
}
