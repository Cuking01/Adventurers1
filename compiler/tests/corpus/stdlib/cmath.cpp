#include <cmath>

int main() {
    double span = std::sqrt(6.25);
    double delta = std::fabs(-1.875);
    if (!std::isfinite(span) || std::isnan(delta) || std::isinf(span)) return -1;
    if (std::fabs(-0.0) != 0.0) return -2;
    return static_cast<int>(span * 1000.0 + delta * 8.0);
}
