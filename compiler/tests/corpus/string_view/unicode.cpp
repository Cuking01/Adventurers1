#include <string_view>

int main() {
    const char name[] = "冰棍";
    std::string_view key = name;
    std::string_view line = "冰棍/寒冰箭❄";
    if (key.size() != sizeof(name) - 1 || line.find('/') != key.size()) return -1;
    if (!line.starts_with(key) || !line.ends_with("❄")) return -2;
    auto ability = line.substr(key.size() + 1);
    if (ability != "寒冰箭❄" || ability.find("冰箭") != sizeof("寒") - 1) return -3;
    if (line.rfind(key) != 0 || line.find("冰", 1) == line.npos) return -4;
    if (key <= "z" || key >= "阳光") return -5;
    return ability.starts_with("寒冰") && ability.ends_with("箭❄");
}
