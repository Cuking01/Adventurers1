#include <utility>
struct Slot {
    int n;
    constexpr Slot& operator=(const Slot& source) {
        n = source.n + 1;
        return *this;
    }
    constexpr Slot& operator=(Slot&& source) {
        n = source.n + 2;
        source.n = 0;
        return *this;
    }
};
struct Packet {
    Slot fields[2];
};
constexpr int run() {
    Packet one{{{2}, {4}}}, two{};
    two = one;
    int count = two.fields[0].n;
    two = std::move(one);
    return count * 100 + one.fields[0].n * 10 + two.fields[1].n;
}
static_assert(run() == 306);
int main() {
    return run();
}
