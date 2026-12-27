#include <bitset>
#include <cstddef>

// Count available positions at, or next to, a marked position.
template <std::size_t N> int candidates(unsigned long long marks, std::size_t blocked) {
    std::bitset<N> active(marks);
    active.set(N - 1);
    auto reachable = active | (active << 1) | (active >> 1);
    reachable.reset(blocked);
    return static_cast<int>(reachable.count());
}

int small(int marks) {
    return candidates<16>(marks, 1);
}
int large(int marks) {
    return candidates<130>(marks, 1);
}

int main() {
    return small(42) * 100 + large(42);
}
