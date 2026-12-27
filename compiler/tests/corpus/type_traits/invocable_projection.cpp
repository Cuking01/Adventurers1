#include <functional>
struct Score {
    int n;
    int get() const { return n; }
};
struct Ptr {
    Score* p;
    Score& operator*() const { return *p; }
};
struct NoAccess {
  private:
    Score& operator*();
};
using Field = decltype(&Score::n);
using Getter = decltype(&Score::get);
static_assert(std::is_invocable_v<Getter, Ptr>);
static_assert(std::is_same_v<std::invoke_result_t<Field, Ptr&>, int&>);
static_assert(!std::is_invocable_v<Getter, NoAccess>);
static_assert(!std::is_invocable_v<Field, void*>);
static_assert(!std::is_invocable_v<Field, int*>);
int main() {
    Score score{5};
    Ptr p{&score};
    std::invoke(&Score::n, p) = 17;
    return std::invoke(&Score::get, p);
}
