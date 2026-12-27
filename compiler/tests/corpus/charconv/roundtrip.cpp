#include <charconv>

// Include every emitted digit in the native/VM comparison.
int main() {
    char output[24]{};
    int check = 0;
    for (int base = 2; base <= 36; ++base) {
        auto encoded = std::to_chars(output, output + 24, -12345, base);
        if (encoded.ec != std::errc{}) return -1;
        for (const char* p = output; p != encoded.ptr; ++p)
            check = (check * 37 + *p) % 10009;
        int value = 0;
        auto decoded = std::from_chars(output, encoded.ptr, value, base);
        if (decoded.ec != std::errc{} || decoded.ptr != encoded.ptr || value != -12345) return -2;
    }
    return check;
}
