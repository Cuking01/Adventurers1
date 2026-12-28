struct Plain {
    int value;
};
struct Empty {};
struct Explicit {
    explicit Explicit(int);
};
struct Implicit {
    Implicit(int);
};
struct Deleted {
    Deleted(int) = delete;
};
class Private {
    Private(int);
};
struct Boolean {
    explicit operator bool() const;
};
template <class T> constexpr int test() {
    int flags = 0;
    if constexpr (requires(T& t) { t = 1; }) flags |= 1;
    if constexpr (requires(T& t) { !t; }) flags |= 2;
    if constexpr (requires { T{1}; }) flags |= 4;
    if constexpr (requires(T& t) { false && t; }) flags |= 8;
    return flags;
}
static_assert(test<int>() == 15 && test<int*>() == 10);
static_assert(test<Plain>() == 4 && test<Empty>() == 0);
static_assert(test<Boolean>() == 10);
static_assert(test<Implicit>() == 5 && test<Explicit>() == 4);
static_assert(test<Deleted>() == 0 && test<Private>() == 0);
int main() {
    return test<Implicit>() + test<Boolean>();
}
