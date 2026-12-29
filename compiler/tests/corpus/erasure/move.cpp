#include <functional>
#include <memory>
#include <utility>
int main() {
    auto add = [p = std::make_unique<int>(7)](int x) { return x + *p; };
    std::move_only_function<int(int)> a(std::move(add));
    auto b = std::move(a);
    int v = b(6);
    b = [](int x) { return x - 1; };
    return b(v);
}
