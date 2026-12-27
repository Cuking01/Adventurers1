#include <charconv>
#include <string_view>

bool option(std::string_view field, int& value) {
    auto cut = field.find('=');
    if (cut == field.npos) return false;
    int parsed = 0;
    auto result = std::from_chars(field.data() + cut + 1, field.data() + field.size(), parsed);
    if (result.ec != std::errc{} || result.ptr != field.end()) return false;
    value = parsed;
    return true;
}
int main() {
    std::string_view line = "冰棍=30;王者铜=45";
    auto sep = line.find(';');
    if (sep == line.npos) return -1;
    int a = 0, b = 0;
    if (!option(line.substr(0, sep), a) || !option(line.substr(sep + 1), b)) return -2;
    if (option("mana=2x", b) || option("mana=", b) || option("mana", b)) return -3;
    char out[5]{};
    auto result = std::to_chars(out, out + 5, a + b);
    return result.ec == std::errc{} && std::string_view(out, result.ptr - out) == "75";
}
