#include <utility>

struct Policy {
    constexpr int check() & { return 2; }
    constexpr int check() && { return 7; }
    constexpr int run() && {
        // A named receiver is an lvalue even in an &&-qualified function.
        int a = check() + this->check() + (*this).check();
        auto local = [this] { return check(); };
        return 100 * a + 10 * local() + std::move(*this).check();
    }
};

constexpr int named(Policy&& policy) {
    Policy* address = &policy;
    return policy.check() * 100 + address->check() * 10 + std::move(policy).check();
}

static_assert(Policy{}.run() == 627);
static_assert(named(Policy{}) == 227);
int main() {
    return 1000 * named(Policy{}) + Policy{}.run();
}
