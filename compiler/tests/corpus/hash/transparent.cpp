#include <unordered_map>
#include <unordered_set>
#include <string>
#include <string_view>

struct NameHash {
    using is_transparent = void;
    std::size_t operator()(std::string_view s) const { return std::hash<std::string_view>{}(s); }
};
struct NameEq {
    using is_transparent = void;
    bool operator()(std::string_view a, std::string_view b) const { return a == b; }
};
int main() {
    std::unordered_map<std::string, int, NameHash, NameEq> names;
    names.emplace("ice", 71);
    names.emplace("cold", 29);
    std::string_view ice("ice");
    if (!names.contains(ice) || names.find(ice)->second != 71) return -1;
    auto r = names.equal_range(ice);
    if (r.first == r.second || r.first->second != 71) return -2;
    if (++r.first != r.second) return -3;
    const auto& c = names;
    std::string_view missing("none");
    if (c.find(missing) != c.end() || c.count(missing) != 0) return -4;
    auto gap = c.equal_range(missing);
    if (gap.first != c.end() || gap.second != c.end()) return -5;
    std::unordered_set<std::string, NameHash, NameEq> words;
    words.emplace("ice");
    return words.find(ice) == words.end() ? -6 : c.find("cold")->second;
}
