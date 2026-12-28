namespace status {
enum class Flag : unsigned { none = 0, frozen = 1, stunned = 2, hidden = 4 };
constexpr Flag operator|(Flag a, Flag b) {
    return static_cast<Flag>(unsigned(a) | unsigned(b));
}
constexpr Flag operator~(Flag a) {
    return static_cast<Flag>(~unsigned(a) & 7u);
}
constexpr Flag& operator|=(Flag& a, Flag b) {
    a = a | b;
    return a;
}
constexpr bool operator!(Flag a) {
    return a == Flag::none;
}
constexpr int operator&(int mask, Flag flag) {
    return int(unsigned(mask) & unsigned(flag));
}
} // namespace status
using status::Flag;
constexpr int test() {
    Flag state = Flag::none;
    if (!!state) return -1;
    Flag& alias = state |= Flag::hidden;
    alias |= Flag::stunned | Flag::frozen;
    return int(state) * 10 + (7 & ~Flag::hidden);
}
static_assert(test() == 73);
int main() {
    return test();
}
