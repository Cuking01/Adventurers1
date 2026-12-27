#include <functional>

int main() {
    int a = 2, b = 4;
    std::reference_wrapper<int> active(a);
    const auto original = active;
    active = b;
    active.get() += 5;
    auto readOnly = std::cref(b);
    readOnly = a;
    a *= 2;
    return active.get() * 100 + readOnly.get() * 10 + original.get();
}
