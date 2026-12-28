#include <concepts>
#include <type_traits>
#include <utility>

template <class T, class U>
concept Mix = requires { true ? std::declval<T>() : std::declval<U>(); };

template <class T> T make();
template <class T, class U> using Result = decltype(false ? make<T>() : make<U>());

struct Base {
    int n;
};
struct Derived : Base {};
struct Hidden : private Base {};
struct Unrelated {};
struct Other : Base {};
struct Diamond : Other, Derived {};
template <class T, class U>
concept Comparable = requires(T a, U b) { a == b; };
template <class T>
concept NullCast = requires(T a) { static_cast<std::nullptr_t>(a); };
struct Left;
struct Right {
    operator Left() const;
};
struct Left {
    operator Right() const;
};
struct Deleted {
    operator Base&() const = delete;
};

static_assert(!Mix<Left, Right>);
static_assert(!Mix<Base&, Deleted>);
static_assert(!Mix<Hidden, Base>);
static_assert(!Mix<Hidden*, Base*> && !Comparable<Base*, Diamond*>);
static_assert(!Mix<int Base::*, int Hidden::*> && !Comparable<int Base::*, int Hidden::*>);
static_assert(Mix<Base*, Derived*> && Comparable<Derived*, Base*>);
static_assert(NullCast<std::nullptr_t> && !NullCast<void*> && !NullCast<int>);
static_assert(!Mix<Unrelated, Base>);
static_assert(Mix<Derived, Base>);
static_assert(Mix<Base&, const Derived&> == false);
static_assert(Mix<const Base&, Derived&>);
static_assert(!Mix<Derived*, Unrelated*>);
static_assert(std::convertible_to<std::nullptr_t, std::nullptr_t>);
static_assert(std::is_same_v<Result<Derived, const Base&>, const Base>);
static_assert(std::is_same_v<Result<const Base&, Derived>, const Base>);
static_assert(std::is_same_v<Result<const Derived&, const Base&>, const Base&>);
static_assert(std::is_same_v<Result<Derived&&, Base&&>, Base&&>);
static_assert(std::is_same_v<Result<Base&, Derived&>, Base&>);

constexpr int score(bool higher) {
    Derived d{{7}};
    Base b{3};
    (higher ? d : b).n += 5;
    const Base& current = b;
    auto choice = higher ? Derived{{2}} : current;
    return 10 * d.n + b.n + choice.n;
}
static_assert(score(true) == 125 && score(false) == 86);
int main() {
    return score(true) - score(false);
}
