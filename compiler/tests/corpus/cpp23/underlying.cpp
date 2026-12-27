#include <type_traits>
#include <utility>
enum Skill : int { basic = 2, strike = 5 };
enum class Mode : unsigned { attack = 3, guard = 7 };
static_assert(std::is_scoped_enum_v<Mode>);
static_assert(std::is_scoped_enum_v<const Mode>);
static_assert(!std::is_scoped_enum_v<Skill>);
static_assert(!std::is_scoped_enum_v<int>);
static_assert(std::is_same_v<decltype(std::to_underlying(Mode::guard)), unsigned>);
static_assert(std::to_underlying(basic) == 2);
int main() {
    return int(std::to_underlying(Mode::guard)) + std::to_underlying(strike);
}
