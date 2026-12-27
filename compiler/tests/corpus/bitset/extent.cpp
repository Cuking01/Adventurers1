#include <bitset>
#include <cstddef>

template <std::size_t N> int check() {
    std::bitset<N> a;
    if (a.size() != N || a.any() || a.all() || !a.none()) return -1;
    a.set();
    if (!a.all() || a.count() != N || a.none()) return -2;
    a.flip();
    if (a.any() || a.count() != 0) return -3;
    a.set(N - 1).flip(0).reset(N - 1);
    if (a.count() != (N == 1 ? 0 : 1)) return -4;
    a.set(0, false);
    if (!a.none()) return -5;
    a.set().reset().set(0);
    if ((a << N).any() || (a >> N).any()) return -6;
    return static_cast<int>((a << (N - 1)).count());
}

int main() {
    return check<1>() + check<63>() + check<64>() + check<65>() + check<128>() + check<129>();
}
