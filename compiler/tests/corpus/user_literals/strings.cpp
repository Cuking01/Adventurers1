#include <cstddef>

constexpr int operator""_code(char ch) {
    return ch;
}
constexpr int operator""_code(const char* text, std::size_t size) {
    int value = text[size]; // The implicit terminator follows the explicit payload.
    for (std::size_t i = 0; i < size; ++i)
        value += text[i] * int(i + 1);
    return value;
}

static_assert('\n'_code == 10 && '\x41'_code == 'A');
static_assert(""_code == 0 && "A\0B"_code == 263);
static_assert("\x41"_code
              "f" == "Af"_code);
static_assert("a"
              R"tag(b)tag"_code
              "c"_code == "abc"_code);
#ifdef __ADVCC__
// In the VM each scalar, including a supplementary character, occupies one cell.
static_assert(u8'冰'_code == 0x51b0 && '😀'_code == 0x1f600);
static_assert("冰\0"
              u8R"(😀)"_code == 0x51b0 + 3 * 0x1f600);
#endif

int main() {
    return 'a'_code +
           "hi\0"
           "!"_code +
           R"tag(\n")tag"_code;
}
