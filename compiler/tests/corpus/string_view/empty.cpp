#include <string_view>

int main() {
    std::string_view empty;
    if (!empty.empty() || empty.begin() != empty.end() || empty != "") return -1;
    if (!empty.substr().empty() || empty.find("") != 0 || empty.rfind("") != 0) return -2;
    if (empty.find('x') != empty.npos || empty.rfind('y') != empty.npos) return -3;
    if (!empty.starts_with("") || !empty.ends_with("")) return -4;
    if (empty.starts_with('a') || empty.ends_with('a')) return -5;
    char cell = 'z';
    if (empty.copy(&cell, 1) != 0 || cell != 'z') return -6;
    empty.remove_prefix(0);
    empty.remove_suffix(0);
    std::string_view live = "skill";
    if (!live.substr(live.size()).empty()) return -7;
    live.remove_prefix(live.size());
    return live == empty;
}
