#include <functional>
#include <type_traits>

int main() {
    int n = 4;
    const int limit = 12;
    std::reference_wrapper<const int> watched = std::ref(n);
    auto stable = std::ref(limit);
    auto second = std::cref(std::ref(n));
    static_assert(std::is_same_v<decltype(stable.get()), const int&>);
    n += 3;
    return watched.get() * 100 + second.get() * 10 + stable.get();
}
