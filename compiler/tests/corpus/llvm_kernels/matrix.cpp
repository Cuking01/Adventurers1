// Adapted from LLVM test-suite Misc/matmul_f64_4x4.c. See README.md for changes.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
void multiply(double* out, const double* a, const double* b) {
    // Make the constant offsets visible and allow output to alias either input.
#define CELL(r, c) (a[4 * r] * b[c] + a[4 * r + 1] * b[4 + c] + \
                    a[4 * r + 2] * b[8 + c] + a[4 * r + 3] * b[12 + c])
#define ROW(i) CELL(i, 0), CELL(i, 1), CELL(i, 2), CELL(i, 3)
    double temp[] = {ROW(0), ROW(1), ROW(2), ROW(3)};
#undef ROW
#undef CELL
    for (int i = 0; i < 16; ++i) out[i] = temp[i];
}

int main() {
    double a[16], b[16], result[16];
    for (int alias = 0; alias < 3; ++alias) {
        for (int i = 0; i != 16; ++i) {
            a[i] = (3 * i) % 11 - 5;
            b[i] = (i % 5 - 2) * 0.25;
        }
        double* out = alias == 0 ? result : (alias == 1 ? a : b);
        multiply(out, a, b);
        for (int i = 0; i != 16; ++i) {
            int ref = 0;
            for (int k = 0; k != 4; ++k) {
                int row = i / 4, col = i % 4;
                ref += ((3 * (row * 4 + k)) % 11 - 5) * ((k * 4 + col) % 5 - 2);
            }
            if (out[i] * 4 != ref) return 1 + i + alias * 16;
        }
    }
    return 0;
}
