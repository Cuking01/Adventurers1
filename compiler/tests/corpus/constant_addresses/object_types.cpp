#include <type_traits>
struct Policy {
    inline static int count = 0;
    static constexpr int maximum = 3;
};
constexpr Policy defaults{};
static_assert(std::is_same_v<decltype(defaults.count), int>);
static_assert(std::is_same_v<decltype((defaults.count)), int&>);
static_assert(std::is_same_v<decltype((Policy{}.count)), int&>);
static_assert(std::is_same_v<decltype(defaults.maximum), const int>);
static_assert(std::is_same_v<decltype((Policy{}.maximum)), const int&>);
constexpr int choose(const Policy& p) {
    return p.maximum > 0 ? p.maximum : p.count;
}
static_assert(choose(defaults) == 3);
int main() {
    defaults.count = 4;
    Policy{}.count += choose(defaults);
    return Policy::count;
}
