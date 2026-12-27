#include <bitset>

int main() {
    std::bitset<0> empty(~0ULL);
    std::bitset<0> other;
    empty.set().flip().reset().flip();
    if (empty.any() || !empty.none() || !empty.all()) return -1;
    if (empty.size() || empty.count() || empty.to_ullong()) return -2;
    if (~other != empty || (empty << 0) != (other >> 64)) return -3;
    return (empty ^ other).all() && (empty | ~other).none() ? 1 : -4;
}
