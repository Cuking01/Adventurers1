#ifndef __ADVCC__
extern "C" void abort();
#endif

struct Item {
    int value;
    constexpr operator int() const = delete;
};

constexpr void advance(int& n) { return static_cast<void>(++n); }
constexpr int run(int n) {
    (void)(n += 2);
    static_cast<void>(Item{++n});
    advance(n);
#ifdef __ADVCC__
    n > 0 ? static_cast<void>(0) : __adv_trap(91);
#else
    n > 0 ? static_cast<void>(0) : abort();
#endif
    return (void(), n);
}
static_assert(run(2) == 6);
int main() { return run(38); }
