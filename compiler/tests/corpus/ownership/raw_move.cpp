#include <memory>
using Owner = std::unique_ptr<int>;
int main() {
    Owner a[] = {std::make_unique<int>(3), std::make_unique<int>(7)};
    auto p = static_cast<Owner*>(::operator new(2 * sizeof(Owner)));
    if (std::uninitialized_move(a, a + 2, p) != p + 2) return -1;
    if (a[0] || a[1] || std::to_address(p[1]) != p[1].get()) return -2;
    int sum = *p[0] + *p[1];
    std::destroy(p, p + 2);
    ::operator delete(p);
    return sum;
}
