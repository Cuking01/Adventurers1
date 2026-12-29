#include <type_traits>
#include <utility>

struct Charge {
    int amount;
    constexpr int read(this const Charge& self) { return self.amount; }
    constexpr void add(this Charge& self, int n) { self.amount += n; }
    constexpr int after(this Charge self, int n) { return self.amount += n; }
    constexpr int operator[](this const Charge& self, int n) { return self.amount + n; }
    constexpr int operator()(this const Charge& self) { return self.amount; }
};

constexpr int total() {
    Charge x{4};
    x.add(3);
    return x.read() + x.after(3) + x[5] + x();
}
static_assert(total() == 36);
using Reader = int (*)(const Charge&);
static_assert(std::is_same_v<decltype(&Charge::read), Reader>);

int main() {
    Charge x{5};
    Reader f = &Charge::read;
    auto* p = &x;
    p->add(1);
    return total() + f(x);
}
