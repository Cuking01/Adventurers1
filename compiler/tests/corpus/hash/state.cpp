#include <unordered_map>
#include <utility>

struct Salt {
    int modulus;
    int offset;
    std::size_t operator()(int n) const { return static_cast<std::size_t>(n % modulus + offset); }
};
struct Equal {
    int modulus;
    bool operator()(int a, int b) const { return a % modulus == b % modulus; }
};
using Table = std::unordered_map<int, int, Salt, Equal>;

int main() {
    Table a(8, Salt{10, 2}, Equal{10});
    Table b(4, Salt{7, 6}, Equal{7});
    a.max_load_factor(0.5);
    b.max_load_factor(2.0);
    a[11] = 21;
    a[16] = 9;
    b[3] = 12;
    b[5] = 8;
    auto pos = a.find(1);
    auto back = b.find(10);
    if (pos == a.end() || back == b.end()) return -1;
    auto saved = &pos->second;
    a.swap(b);
    if (a.key_eq().modulus != 7 || b.hash_function().offset != 2) return -2;
    if (a.max_load_factor() != 2.0 || b.max_load_factor() != 0.5) return -3;
    if (pos != b.find(21) || back != a.find(17) || b.at(26) != 9) return -4;
    Table moved(std::move(a));
    if (back != moved.find(24) || moved.key_eq().modulus != 7 || moved.hash_function().offset != 6) return -5;
    moved = std::move(b);
    if (moved.key_eq().modulus != 10 || moved.max_load_factor() != 0.5) return -6;
    if (moved.hash_function().offset != 2 || moved.at(31) != 21) return -7;
    moved.rehash(64);
    if (&moved.at(1) != saved || moved.bucket(1) != moved.bucket(11)) return -8;
    if (moved.try_emplace(56, 100).second || moved.erase(46) != 1 || moved.size() != 1) return -9;
    return moved.at(11) + moved.at(101);
}
