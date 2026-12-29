#include <map>
#include <set>
#include <string>
#include <string_view>

struct Key { int id; };
struct ById {
    using is_transparent = void;
    bool operator()(const Key& a, const Key& b) const { return a.id < b.id; }
    bool operator()(const Key& a, int b) const { return a.id < b; }
    bool operator()(int a, const Key& b) const { return a < b.id; }
};
int main() {
    std::map<Key, int, ById> table;
    table.try_emplace(Key{7}, 70);
    table.try_emplace(Key{2}, 20);
    table.try_emplace(Key{10}, 100);
    int id = 7;
    if (table.find(id)->second != 70 || !table.contains(id) || table.count(8)) return -1;
    if (table.lower_bound(3)->first.id != 7 || table.upper_bound(7)->first.id != 10) return -2;
    auto r = table.equal_range(id);
    if (r.first->second != 70 || r.second->second != 100) return -3;
    const auto& c = table;
    auto gap = c.equal_range(8);
    if (gap.first != gap.second || gap.first->second != 100) return -4;
    if (!c.value_comp()(*c.begin(), *c.find(10))) return -5;
    std::set<std::string, std::less<>> names;
    names.emplace("alice");
    std::string_view query("alice");
    if (!names.contains(query) || names.upper_bound(query) != names.end()) return -6;
    return c.find(2)->second + c.lower_bound(6)->second;
}
