// The TS runtime is compiled to VM instructions. No call here depends on
// a platform libm, host floating point environment or native remainder().
double __ts_mod(double a, double b) {
    double x = a < 0 ? -a : a;
    double y = b < 0 ? -b : b;
    if (y != y || y == 0 || x - x != 0) return (x - x) / (x - x);
    if (x < y) return a;
    // Binary long division. A double quotient need not retain the low
    // integer bits needed to recover a small exact remainder.
    double scale = y;
    while (scale + scale <= x)
        scale += scale;
    for (;;) {
        if (x >= scale) x -= scale;
        if (scale == y) break;
        scale *= 0.5;
    }
    return a < 0 ? -x : x;
}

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
