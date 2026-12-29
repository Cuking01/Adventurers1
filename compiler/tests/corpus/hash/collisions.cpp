#include <unordered_map>
struct Hash {
    int bias;
    std::size_t operator()(int key) const { return (key + bias) & 1; }
};
int main() {
    std::unordered_map<int, int, Hash> m(4, Hash{1});
    m.max_load_factor(0.5);
    m.reserve(8);
    for (int i = 0; i < 8; ++i) m.try_emplace(i, i * 3);
    auto* address = &m.at(3);
    m.rehash(64);
    if (address != &m[3] || m.size() != 8 || m.load_factor() > m.max_load_factor()) return -1;
    if (m.bucket_size(m.bucket(0)) != 4 || m.hash_function().bias != 1) return -2;
    const auto& values = m;
    auto i = values.bucket(2);
    int total = 0;
    for (auto it = values.begin(i); it != values.end(i); ++it) total += it->second;
    if (total != 36) return -3;
    for (int k = 0; k < 8; k += 2) if (!m.erase(k)) return -4;
    if (m.bucket_size(i) != 0) return -5;
    auto range = m.equal_range(3);
    auto pos = range.first;
    if (pos == range.second || (pos++)->second != 9 || pos != range.second) return -6;
    m.erase(m.find(1));
    for (const auto& entry : m) total += entry.second;
    return total;
}
