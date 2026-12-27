#include <functional>
#include <type_traits>
#include <utility>

int main() {
    int x = 5, y = 3;
    auto alias = std::ref(x);
    const auto data = std::make_pair(alias, std::cref(y));
    static_assert(std::is_same_v<decltype(data), const std::pair<int&, const int&>>);
    std::pair raw{alias, 7};
    static_assert(std::is_same_v<decltype(raw), std::pair<std::reference_wrapper<int>, int>>);
    y = 2;
    data.first *= data.second;
    raw.first.get() += raw.second;
    return x;
}
