#include <utility>
enum class A { a };
enum Other { none };
struct Number {
    operator int() const { return 4; }
};
struct Explicit {
    explicit operator int() const { return 4; }
};
struct Obj {
    Obj(int) {}
};
struct Direct {
    explicit Direct(int) {}
};
struct B {};
struct D : B {};
static_assert(std::is_convertible_v<void, void>);
static_assert(!std::is_convertible_v<void, int>);
static_assert(!std::is_convertible_v<int, void>);
static_assert(std::is_convertible_v<int, double>);
static_assert(!std::is_convertible_v<A, int>);
static_assert(std::is_convertible_v<Other, int>);
static_assert(std::is_convertible_v<Number, int>);
static_assert(!std::is_convertible_v<Explicit, int>);
static_assert(std::is_convertible_v<int, Obj>);
static_assert(!std::is_convertible_v<int, Direct>);
static_assert(std::is_convertible_v<D*, B*>);
static_assert(!std::is_convertible_v<B*, D*>);
static_assert(!std::is_convertible_v<int, int&>);
static_assert(std::is_convertible_v<int, const int&>);
struct Hide : private B {};
struct R : B {};
struct Diamond : D, R {};
struct Any {
    Any(int) = delete;
};
struct NoCopy {
    NoCopy(const NoCopy&) = delete;
};
struct Secret {
  private:
    Secret(int) {}
};
struct Bad {
  private:
    operator int() const;
};
struct Interface {
    virtual int f() = 0;
};
struct Impl : Interface {
    int f() override { return 0; }
};
static_assert(!std::is_convertible_v<Hide*, B*>);
static_assert(!std::is_convertible_v<Diamond*, B*>);
static_assert(!std::is_convertible_v<const int*, int*>);
static_assert(!std::is_convertible_v<int**, const int**>);
static_assert(!std::is_convertible_v<int*, double*>);
static_assert(!std::is_convertible_v<int, int*>);
static_assert(!std::is_convertible_v<int, Any>);
static_assert(!std::is_convertible_v<int, Secret>);
static_assert(!std::is_convertible_v<Bad, int>);
static_assert(!std::is_convertible_v<NoCopy&, NoCopy>);
static_assert(!std::is_convertible_v<Impl&, Interface>);
static_assert(std::is_convertible_v<decltype(nullptr), int*>);
static_assert(std::is_convertible_v<D&, const B&>);
static_assert(std::is_convertible_v<D&&, B&&>);
static_assert(!std::is_convertible_v<D&, B&&>);
static_assert(std::is_convertible_v<int[2], int*>);
static_assert(!std::is_convertible_v<int*, int[2]>);
static_assert(std::is_convertible_v<int(int), int (*)(int)>);
static_assert(!std::is_convertible_v<int (*)(int), int(int)>);
int main() {
    return std::is_convertible_v<D*, B*>;
}
