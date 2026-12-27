#include <functional>
#include <memory>
#include <tuple>
#include <utility>

int main() {
    int current = 3;
    const int other = 5;
#if REJECT_CASE == 1
    return std::ref(1).get();
#elif REJECT_CASE == 2
    return std::cref(1).get();
#elif REJECT_CASE == 3
    return std::cref(std::move(other)).get();
#elif REJECT_CASE == 4
    std::reference_wrapper<const int> invalid(1);
    return invalid.get();
#elif REJECT_CASE == 5
    auto observer = std::cref(current);
    observer = 1;
    return observer.get();
#elif REJECT_CASE == 6
    std::cref(current).get() = 4;
    return current;
#elif REJECT_CASE == 7
    auto args = std::make_tuple(std::cref(current));
    std::get<0>(args) = 4;
    return current;
#elif REJECT_CASE == 8
    auto args = std::make_pair(std::cref(current), 1);
    args.first = 4;
    return current;
#elif REJECT_CASE == 9
    return *std::addressof(std::move(other));
#elif REJECT_CASE == 10
    return *std::addressof(3);
#else
    auto writable = std::ref(std::ref(current));
    auto observer = std::cref(std::ref(current));
    writable.get() += other;
    return observer.get();
#endif
}
