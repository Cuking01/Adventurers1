// Inspired by LLVM test-suite Misc/mandel.c. See README.md for changes.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
int escape(double a, double b) {
    double real = 0, imag = 0;
    for (int i = 1; i <= 10; ++i) {
        double nextReal = real * real - imag * imag + a;
        imag = real * imag * 2 + b;
        real = nextReal;
        if (real * real + imag * imag >= 4) return i;
    }
    return 0;
}

int main() {
    const int expected[8][8] = {
        {1, 1, 1, 1, 1, 1, 1, 1},
        {1, 1, 2, 2, 2, 2, 2, 1},
        {1, 2, 3, 4, 0, 2, 2, 2},
        {1, 3, 5, 0, 0, 5, 2, 2},
        {1, 0, 0, 0, 0, 5, 2, 2},
        {1, 3, 5, 0, 0, 5, 2, 2},
        {1, 2, 3, 4, 0, 2, 2, 2},
        {1, 1, 2, 2, 2, 2, 2, 1},
    };
    for (int y = 0; y != 8; ++y)
        for (int x = 0; x != 8; ++x)
            if (escape(x * 0.5 - 2, y * 0.5 - 2) != expected[y][x]) return 1 + 8 * y + x;
    return 0;
}
