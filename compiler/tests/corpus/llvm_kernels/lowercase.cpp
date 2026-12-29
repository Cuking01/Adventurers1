// Adapted from LLVM test-suite Misc/lowercase.c. See README.md for changes.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
bool lower(const unsigned* input, unsigned* output, int count) {
    unsigned seen = 0;
    for (int i = 0; i < count; ++i) {
        unsigned c = input[i];
        seen |= c;
        output[i] = c | ((c >= 'A' && c <= 'Z') << 5);
    }
    return seen < 128;
}

int main() {
    unsigned src[32]{}, out[32]{};
    if (!lower(src, out, 0)) return 1;
    for (unsigned base = 0; base < 256; base += 32) {
        for (unsigned i = 0; i != 32; ++i) src[i] = base + i;
        if (lower(src, out, 32) != (base < 128)) return 2;
        for (unsigned i = 0; i != 32; ++i) {
            auto wanted = src[i];
            if (wanted >= 65 && wanted <= 90) wanted += 32;
            if (out[i] != wanted) return 3;
        }
    }
    src[0] = 0x96ea;
    src[1] = 'Z';
    if (lower(src, src, 2) || src[0] != 0x96ea || src[1] != 'z') return 4;
    return 0;
}
