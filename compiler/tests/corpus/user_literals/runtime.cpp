#include <cstddef>

namespace trace {
int calls = 0;
int operator""_mark(unsigned long long value) {
    return int(value) + 10 * ++calls;
}
int operator"" _mark(const char* text, std::size_t len) {
    ++calls;
    return len ? text[len - 1] + text[len] : 0;
}
} // namespace trace

int main() {
    using trace::operator""_mark;
    int result = -3_mark;
    result += "first\0!"_mark;
    if (false) result += 1_mark;
    result += 4_mark;
    result += ""_mark;
    return result * 100 + trace::calls;
}
