#include <charconv>

int main() {
    char raw[4]{};
    auto first = std::to_chars(raw, raw + 3, 100);
    auto second = std::to_chars(raw, raw + 3, 255);
    auto failed = std::to_chars(raw + 3, raw + 3, 1);
    if (first != second || first == failed || failed.ec != std::errc::value_too_large) return -1;
    int n = 0;
    auto a = std::from_chars(raw, raw + 3, n);
    auto b = std::from_chars(raw, raw + 3, n, 16);
    auto bad = std::from_chars(raw + 3, raw + 3, n);
    if (a != b || a == bad || bad.ec != std::errc::invalid_argument) return -2;
    return n;
}
