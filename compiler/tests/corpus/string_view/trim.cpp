#include <string_view>

std::string_view trim(std::string_view text) {
    auto first = text.find_first_not_of(" \t");
    if (first == std::string_view::npos) return {};
    text.remove_prefix(first);
    auto last = text.find_last_not_of(" \t");
    text.remove_suffix(text.size() - last - 1);
    return text;
}

int main() {
    auto skill = trim(" \t frost bolt \t ");
    if (!trim("\t ").empty() || skill != "frost bolt") return -1;
    auto split = skill.find(' ');
    auto first = skill.substr(0, split);
    auto second = skill.substr(split + 1);
    if (!first.starts_with("fr") || !first.ends_with('t')) return -2;
    if (!second.starts_with('b') || !second.ends_with("olt")) return -3;
    return first.length() * 10 + second.size();
}
