#include <charconv>

int main() {
    const char token[] = {'8', '1', '\0', '4', '9', '2'};
    int value = 0;
    auto left = std::from_chars(token, token + 6, value);
    if (left.ec != std::errc{} || left.ptr != token + 2 || value != 81) return -1;
    auto right = std::from_chars(token + 3, token + 5, value);
    if (right.ec != std::errc{} || right.ptr != token + 5 || value != 49) return -2;
    auto empty = std::from_chars(token + 5, token + 5, value);
    if (empty.ec != std::errc::invalid_argument || empty.ptr != token + 5 || value != 49) return -3;
    auto tail = std::from_chars(right.ptr, token + 6, value);
    if (tail.ec != std::errc{} || tail.ptr != token + 6 || value != 2) return -4;
    return value;
}
