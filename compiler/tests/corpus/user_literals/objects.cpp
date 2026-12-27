struct Duration {
    int ticks;
    constexpr int remaining(int elapsed) const { return ticks > elapsed ? ticks - elapsed : 0; }
};

namespace timing {
constexpr Duration operator""_sec(unsigned long long n) {
    return {int(n * 40)};
}
} // namespace timing

using timing::operator"" _sec;
constexpr Duration countdown = 3_sec;
static_assert(countdown.remaining(19) == 101);
static_assert((4_sec).ticks == 160);

template <class T> constexpr T next(T start) {
    return start + (1_sec).ticks;
}

int main() {
    int queue[(2_sec).ticks] = {};
    queue[next(4)] = (5_sec).remaining(11);
    return queue[44] + next(1);
}
