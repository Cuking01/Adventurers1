#include <unordered_map>
#ifndef HASH_STEPS
#define HASH_STEPS 15
#define HASH_KEYS 7
#endif
struct Cluster {
    std::size_t operator()(int key) const { return key % 5; }
};
int main() {
    std::unordered_map<int, int, Cluster> m;
    unsigned seed = 1024;
    int expected[HASH_KEYS]{};
    for (int i = 1; i <= HASH_STEPS; ++i) {
        seed = (seed * 11 + 9321) % 65521;
        int key = seed % HASH_KEYS;
        if (seed & 1) {
            expected[key] = i;
            m.insert_or_assign(key, i);
        } else {
            expected[key] = 0;
            m.erase(key);
        }
        if (i % 4 == 0) m.rehash(seed % (2 * HASH_KEYS));
        int count = 0;
        for (int k = 0; k < HASH_KEYS; ++k) {
            auto it = m.find(k);
            if (expected[k]) {
                if (it == m.end() || it->first != k || it->second != expected[k]) return 1;
                ++count;
            } else if (it != m.end()) return 2;
        }
        if (int(m.size()) != count) return 3;
        for (auto& x : m) {
            if (expected[x.first] != x.second || --count < 0) return 4;
        }
        if (count) return 5;
    }
    return 0;
}
