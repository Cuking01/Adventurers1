#include <functional>

int released;
struct Scope {
    int value;
    ~Scope() { released += value; }
};
struct Target {
    int n;
    double scaled(double factor) const { return n * factor; }
};
int main() {
    Target t{7};
    std::invoke_r<int&>(&Target::n, std::ref(t)) += 2;
    auto amount = std::invoke_r<int>(&Target::scaled, &t, 1.5);
    std::invoke_r<void>([](int x) { return Scope{x}; }, 3);
    if (released != 3) return -1;
    std::invoke_r<void>([&] { ++t.n; });
    return t.n * 100 + amount;
}
