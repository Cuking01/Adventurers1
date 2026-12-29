#include <any>
#include <memory>
#include <type_traits>
#include <utility>

struct Counter { int n; };
using Only = std::unique_ptr<int>;
static_assert(!std::is_constructible_v<std::any, Only>);
struct Item {
    explicit Item(int, int) {}
};
using Tag = std::in_place_type_t<Item>;
static_assert(std::is_constructible_v<std::any, Tag, int, int>);
static_assert(!std::is_constructible_v<std::any, Tag, int>);
int main() {
    std::any a;
    if (a.has_value() || a.type() != typeid(void) || std::any_cast<int>(&a)) return -1;
    std::any* empty = nullptr;
    if (std::any_cast<int>(empty)) return -2;
    a = 20;
    const std::any& view = a;
    if (view.type() != typeid(int) || std::any_cast<unsigned>(&a)) return -3;
    auto b = std::make_any<int>(10);
    auto& ref = b.emplace<int>(22);
    if (&ref != std::any_cast<int>(&b)) return -4;
    std::any_cast<int&>(a) += std::any_cast<int>(b);
    if (std::any_cast<const int&>(view) != 42 || *std::any_cast<const int>(&a) != 42) return -5;
    b = Counter{15};
    std::swap(a, b);
    if (a.type() != typeid(Counter) || std::any_cast<Counter&>(a).n != 15) return -6;
    auto copy = a;
    std::any_cast<Counter&>(copy).n += 3;
    if (std::any_cast<Counter>(view).n != 15) return -7;
    a.reset();
    if (a.has_value() || std::any_cast<Counter>(&a)) return -8;
    return std::any_cast<int>(std::move(b));
}
