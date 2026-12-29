#include <functional>
#include <utility>
int add(int x) { return x + 9; }
int main() {
    using F = std::function<int(int)>;
    F a = nullptr;
    int (*p)(int) = nullptr;
    F b(p);
    if (a || b || a != nullptr || nullptr != b) return -1;
    a = add;
    auto twice = [](int x) { return 2 * x; };
    b = twice;
    if (a(2) != 11 || b(3) != 6) return -2;
    std::swap(a, b);
    if (a(2) != 4 || b(3) != 12) return -3;
    a = b;
    b = nullptr;
    a = a;
    return a(4) + (b == nullptr);
}
