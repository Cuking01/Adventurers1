#include <charconv>
#include <string_view>
#include <system_error>

bool reject(std::string_view token) {
    int value = 17;
    auto parsed = std::from_chars(token.begin(), token.end(), value);
    return parsed.ec == std::errc::invalid_argument && parsed.ptr == token.begin() && value == 17;
}

int main() {
    if (!reject("") || !reject("-") || !reject("-x") || !reject("--3")) return -1;
    if (!reject("+4") || !reject(" 8") || !reject("\t5") || !reject("nine")) return -2;
    std::string_view negative = "-1";
    unsigned value = 42;
    auto result = std::from_chars(negative.begin(), negative.end(), value);
    if (result.ec != std::errc::invalid_argument || result.ptr != negative.begin() || value != 42) return -3;
    std::string_view bad = "9a";
    auto octal = std::from_chars(bad.begin(), bad.end(), value, 8);
    if (octal.ec != std::errc::invalid_argument || octal.ptr != bad.begin()) return -4;
    return value;
}
