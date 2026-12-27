#include <array>
#include <utility>
constexpr std::array coefficients{3, 4, 5, 6};
static_assert(coefficients.size() == 4);
static_assert(coefficients[1] == 4);
static_assert(std::pair{1, 7}.second == 7);
constexpr std::pair option{coefficients[2], coefficients[3]};
int main() {
    return option.first * 10 + option.second;
}
