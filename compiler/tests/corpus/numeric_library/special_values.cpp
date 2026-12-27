#include <cmath>
#include <limits>

int main() {
    double infinity = std::numeric_limits<double>::infinity();
    double missing = std::numeric_limits<double>::quiet_NaN();
    if (infinity <= 0.0 || !std::isinf(infinity) || std::isfinite(infinity)) return -1;
    if (!std::isnan(missing) || std::isfinite(missing) || std::isinf(missing)) return -2;
    return std::isinf(-infinity) + 2 * std::isnan(missing + 1.0);
}
