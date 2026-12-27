#include <string_view>
#include <optional>

std::optional<std::string_view> after_slash(std::string_view text) {
    auto cut = text.find('/');
    if (cut == text.npos) return std::nullopt;
    return text.substr(cut + 1);
}

int main() {
    auto ability = after_slash("冰棍/寒冰箭");
    if (!ability || ability->find("冰") == std::string_view::npos) return -1;
    auto empty = after_slash("ice/");
    if (!empty || !empty->empty()) return -2;
    auto missing = after_slash("plain");
    if (missing || missing.value_or("wait") != "wait") return -3;
    if (ability.value_or("wait") != "寒冰箭") return -4;
    return empty.has_value() && !missing.has_value();
}
