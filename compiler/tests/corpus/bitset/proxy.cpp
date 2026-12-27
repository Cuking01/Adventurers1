#include <bitset>

int main() {
    using Flags = std::bitset<130>;
    Flags a(2);
    Flags b;
    Flags::reference first = a[1];
    auto alias = first;
    auto other = a[65];
    other = first;
    alias.flip();
    if (first || !other || !~first) return -1;
    b[0] = a[65];
    a[129] = b[129] = true;
    (b[1] = a[1]).flip();
    a[64] = ~other;
    other = a[65];
    if (!a.test(65) || b.count() != 3 || a.count() != 2) return -2;
    other = a[1];
    if (other || first || a.test(65)) return -3;
    std::bitset<3> small;
    small[2] = a[129];
    b[129] = small[1];
    if (!small.test(2) || b.test(129)) return -4;
    b.reset();
    if (!a[129]) return -5;
    const Flags& view = a;
    auto snapshot = view[129];
    a.flip(129);
    return snapshot && !view[129] && !a.any() ? 1 : -6;
}
