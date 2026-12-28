#include <type_traits>
struct Base {
    int n;
    constexpr Base(int x) : n(x) {}

  protected:
    constexpr Base(const Base& source) : n(source.n + 1) {}
    constexpr Base& operator=(const Base& source) {
        n = source.n + 2;
        return *this;
    }
};

struct Entry : Base {};
static_assert(std::is_copy_constructible_v<Entry>);
static_assert(std::is_copy_assignable_v<Entry>);
static_assert(!std::is_copy_constructible_v<Base>);
static_assert(!std::is_copy_assignable_v<Base>);
constexpr int run() {
    Entry first{{3}}, second{{8}};
    Entry copy = first;
    second = first;
    return copy.n * 10 + second.n;
}

static_assert(run() == 45);
int main() {
    return run();
}
