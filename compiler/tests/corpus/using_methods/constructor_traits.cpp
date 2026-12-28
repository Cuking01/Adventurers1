#include <type_traits>

struct Raw {
    explicit Raw(int) {}
    Raw(double) = delete;

  protected:
    Raw() {}
};
struct Lock {
    Lock() = delete;
};
struct Plan : Raw {
    using Raw::Raw;
};
struct Locked : Raw {
    using Raw::Raw;
    Lock lock;
};
struct Key {
    Key(int) {}
};
struct Missing : Key {
    using Key::Key;
    int& value;
};
struct Other {
    Other() = default;
    Other(int) {}
};
struct Conflict : Raw, Other {
    using Other::Other;
    using Raw::Raw;
};
static_assert(!std::is_aggregate_v<Plan>);
static_assert(std::is_default_constructible_v<Plan>);
static_assert(std::is_constructible_v<Plan, int>);
static_assert(!std::is_constructible_v<Plan, double>);
static_assert(!std::is_convertible_v<int, Plan>);
static_assert(!std::is_constructible_v<Conflict, int>);
static_assert(!std::is_constructible_v<Locked, int>);
static_assert(!std::is_constructible_v<Missing, int>);
static_assert(!std::is_convertible_v<int, Missing>);
static_assert(std::is_copy_constructible_v<Plan>);
int main() {
    Plan x;
    Plan y(x);
    return 1;
}
