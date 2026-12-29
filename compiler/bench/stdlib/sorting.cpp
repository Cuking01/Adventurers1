// Each workload runs three separate decisions: prepare, sort and verify.
// Keep the inputs out of the sort frame, away from stack capacity checks.
#include <algorithm>

int values[192];
unsigned phase;
int decide(int seed) {
    int test = int(phase / 3);
    unsigned step = phase++ % 3;
    int n = test < 5 ? 16 : (test < 10 ? 64 : 192);
    int kind = test % 5;
    if (step == 0) {
        for (int i = 0; i < n; ++i) {
            int x = i;
            if (kind == 1) x = n - 1 - i;
            if (kind == 2) x = (i * 59 + seed) % n;
            if (kind == 3) x = (i * 13 + seed) % 5;
            if (kind == 4) x = (i == 1 ? n - 2 : (i == n - 2 ? 1 : i));
            values[i] = x;
        }
        return n;
    }
    if (step == 1) {
#if STABLE
        std::stable_sort(values, values + n);
#else
        std::sort(values, values + n);
#endif
        return values[n / 2];
    }
    int sum = 0;
    for (int i = 0; i < n; ++i) {
        if (i && values[i] < values[i - 1]) return -1;
        sum += (i + 1) * values[i];
    }
    return sum;
}
