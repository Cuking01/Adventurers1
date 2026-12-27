#include <functional>

int main() {
    int x = 2, y = 7;
    auto current = std::ref(x);
    auto snapshot = std::ref(current);
    std::reference_wrapper<std::reference_wrapper<int>> link(current);
    current = std::ref(y);
    snapshot.get() += 1;
    link.get().get() += 2;
    return x * 10 + y;
}
