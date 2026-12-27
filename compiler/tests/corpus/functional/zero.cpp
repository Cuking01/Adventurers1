#include <functional>

int main() {
    int calls = 0;
    auto next = [&]() -> int& { return ++calls; };
    std::invoke(next) += 2;
    auto bound = std::ref(next);
    std::invoke(bound) += 3;
    return calls;
}
