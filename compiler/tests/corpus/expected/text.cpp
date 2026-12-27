#include <expected>
#include <string_view>

using Name = std::string_view;
using Parse = std::expected<Name, Name>;

Parse take_skill(Name input) {
    auto cut = input.find('/');
    if (cut == input.npos) return std::unexpected<Name>(std::in_place, "missing");
    auto part = input.substr(cut + 1);
    if (part.empty()) return std::unexpected<Name>(std::in_place, "empty");
    return part;
}

int main() {
    const auto skill = take_skill("冰棍/寒冰箭");
    if (!skill || *skill != "寒冰箭" || skill->empty()) return -1;
    const auto blank = take_skill("ice/");
    if (blank || blank.error() != "empty") return -2;
    const auto missing = take_skill("ice");
    if (missing || missing.error() != "missing") return -3;
    return missing.value_or("idle") == "idle";
}
