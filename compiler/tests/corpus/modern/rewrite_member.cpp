struct Base {
    int value;
    constexpr bool operator==(int v) const { return value == v; }
};
struct Derived : Base {
    bool operator!=(int v) const = delete;
};
struct Other : Derived {
    constexpr bool operator!=(double) const { return true; }
};
struct Member {
    template<class T> constexpr bool operator==(T n) const { return n == 2; }
    template<class U> bool operator!=(U n) const = delete;
};
struct Hidden {
    friend constexpr bool operator==(Hidden, int n) { return n == 1; }
    friend constexpr bool operator!=(Hidden, int n) { return n != 1; }
};
struct Proxy {
    constexpr int operator==(int n) const { return n + 2; }
};
template<class X> concept Reverse = requires(X x) { 0 == x; };
template<class X> concept Negated = requires(X x) { x != 0; };

static_assert(Reverse<Base> && !Reverse<Derived> && Reverse<Other>);
static_assert(!Reverse<Member> && Member{} == 2);
static_assert(Reverse<Hidden> && 1 == Hidden{});
static_assert(!Reverse<Proxy> && !Negated<Proxy> && (Proxy{} == 5) == 7);
int main() {
    Other other{{{6}}};
    if (6 != other || !(7 != other) || !(1 == Hidden{})) return 1;
    return (Proxy{} == 40);
}
