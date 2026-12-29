#undef NDEBUG
#include <cassert>

struct Ready {
    int value;
    constexpr explicit operator bool() const { return value > 0; }
};

constexpr int check(int value) {
    assert(Ready{value});
    return value;
}
static_assert(check(4) == 4);

#define NDEBUG
#include <cassert>
constexpr int disabled() {
    int n = 1;
    assert(++n);
    assert(undeclared_expression);
    return n;
}
static_assert(disabled() == 1);

#undef NDEBUG
#include <cassert>
int main() {
    int n = disabled();
    if (n == 1) assert(++n == 2);
    else return -1;
    return (assert(Ready{n}), check(n));
}
