#include <type_traits>
#include <variant>

struct Hit {
    int slot;
    int power;
};
using Decision = std::variant<std::monostate, Hit, int, bool>;

static_assert(std::variant_size_v<Decision> == 4);
static_assert(std::variant_size_v<const Decision> == 4);
static_assert(std::is_same_v<std::variant_alternative_t<1, Decision>, Hit>);
static_assert(std::is_same_v<std::variant_alternative_t<2, const Decision>, const int>);

int main() {
    Decision d;
    if (d.index() != 0 || !std::holds_alternative<std::monostate>(d)) return -1;
    if (std::get<0>(d) != std::monostate{}) return -2;
    d = Hit{2, 9};
    if (!std::holds_alternative<Hit>(d) || d.index() != 1) return -3;
    std::get<Hit>(d).power += 2;
    const Decision& view = d;
    int saved = std::get<1>(view).power;
    d = 17;
    if (d.valueless_by_exception() || d.index() != 2) return -4;
    saved += std::get<int>(view);
    d = false;
    if (!std::holds_alternative<bool>(d) || std::get<3>(d)) return -5;
    return saved + static_cast<int>(view.index());
}
