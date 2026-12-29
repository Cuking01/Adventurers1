#include <map>
#include <utility>
int main() {
    std::map<int, int> m{{7, 4}, {3, 1}, {5, 2}};
    auto kept = m.find(5);
    auto duplicate = m.insert({5, 70});
    if (duplicate.second || duplicate.first != kept || kept->second != 2) return -1;
    m[7] += 2;
    int k = 2;
    if (m[k] != 0) return -2;
    m.emplace(8, 8);
    m.try_emplace(4, 10);
    if (m.insert_or_assign(3, 30).second || m.at(3) != 30) return -3;
    std::map<int, int>::const_iterator p = kept;
    if (p != kept || p->second != 2) return -4;
    m.erase(7);
    m.erase(m.begin());
    const auto& values = m;
    if (values.at(3) != 30 || values.begin()->first != 3 || values.size() != 4) return -5;
    int result = 0;
    for (const auto& entry : values) result += entry.second;
    return result;
}
