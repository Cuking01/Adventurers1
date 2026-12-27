using U = unsigned long long;
using I = long long;

U strategy(U x, U y) {
    I a = I(x & 65535) - 32768;
    I b = I(y & 65535) - 32768;
    I lo = a < b ? a : b;
    I hi = a <= b ? b : a;
    double u = double(a) * 0.25;
    double v = double(b) * 0.25;
    double p = u * v;
    double value = (p + u) / (p + 0.03125);
    double tie = (u + v) / (v + u + 0.125);
    return U(hi - lo) ^ U((value + tie + 1000000.0) * 32.0);
}

int main() {
    U hash = 0;
    for (U i = 0; i < 16; ++i)
        hash = hash * 17 + strategy(32765 + i, hash);
    return int(hash & 65535);
}
