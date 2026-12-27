#include <type_traits>
struct Public {
    ~Public();
};
struct Never {
    ~Never() = delete;
};
struct Restricted {
  protected:
    ~Restricted();
};
struct Child : Restricted {};
struct Wrapper {
    Never value;
};
struct Private {
  private:
    ~Private();
};
struct Holder {
    Private data[2];
};
struct OnlyRef {
    Private& ref;
};
using Fn = void(int);
static_assert(std::is_destructible_v<int>);
static_assert(std::is_destructible_v<int[2][3]>);
static_assert(std::is_destructible_v<Fn&>);
static_assert(std::is_destructible_v<Fn*>);
static_assert(!std::is_destructible_v<Fn>);
static_assert(!std::is_destructible_v<int[]>);
static_assert(!std::is_destructible_v<void>);
static_assert(std::is_destructible_v<Public>);
static_assert(!std::is_destructible_v<Never>);
static_assert(!std::is_destructible_v<Restricted>);
static_assert(std::is_destructible_v<Child>);
static_assert(!std::is_destructible_v<Wrapper>);
static_assert(!std::is_destructible_v<Private[3]>);
static_assert(!std::is_destructible_v<Holder>);
static_assert(std::is_destructible_v<OnlyRef>);
static_assert(!std::is_copy_constructible_v<Holder>);
static_assert(std::is_destructible_v<Never&>);
int main() {
    return 11;
}
