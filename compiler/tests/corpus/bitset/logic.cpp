#include <bitset>

int main() {
    using Set = std::bitset<127>;
    Set a(0x81);
    Set b(0x11);
    a.set(65).set(126);
    b.set(64).set(65);
    Set both = a & b;
    Set either = a | b;
    Set only = a ^ b;
    if (a == b || a.count() != 4 || b.count() != 4) return -1;
    if (both.count() != 2 || !both[0] || !both[65]) return -2;
    if (either.count() != 6 || only.count() != 4) return -3;
    if (~only != (both | ~either)) return -4;
    if (!(a | ~a).all() || !(a & ~a).none()) return -5;
    auto saved = a;
    a |= a;
    a &= a;
    if (saved != a || !(a ^= a).none()) return -6;
    ((a |= either) &= b) ^= both;
    return static_cast<int>(a.count() * 100 + (~b).count());
}
