#include <cmath>

// Keep JS remainder and the script library on the same VM-only implementation.
double __ts_mod(double a, double b) { return std::fmod(a, b); }

// Keep this entry point for previously emitted objects. New TS code uses FRINT.
// op 0 truncates, 1 floors, 2 ceils, 3 rounds ties towards +infinity.
// The input range check excludes NaN/Infinity and all large integral values.
double __ts_round(double x, unsigned op) {
    if (x == 0 || !(x > -4503599627370496.0 && x < 4503599627370496.0)) return x;
    double v = static_cast<double>(static_cast<int>(x));
    if (op == 1 && x < v) return v - 1;
    if (op == 2 && x > v) return v + 1;
    if (op == 3) {
        if (x - v >= 0.5) return v + 1;
        if (v - x > 0.5) return v - 1;
    }
    return v == 0 && x < 0 ? -0.0 : v;
}
