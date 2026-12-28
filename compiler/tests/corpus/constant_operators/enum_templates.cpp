namespace script {
enum class Slot { left = 1, center = 2 };
enum class Other { right = 3, left = 1 };
template <class T> constexpr int operator*(T n, Slot s) {
    return int(n) * 10 + int(s);
}
constexpr bool operator==(Slot, Slot) {
    return false;
}
constexpr bool operator==(Slot, int n) {
    return n == 10;
}
constexpr int operator-(Slot x) {
    return 100 - int(x);
}
constexpr Slot& operator-=(Slot& s, int count) {
    s = Slot(int(s) - count);
    return s;
}
} // namespace script
using script::Other;
using script::Slot;
static_assert(!(Slot::left == Slot::left));
static_assert(Other::left == Other::left);
static_assert(Other::left != Other::right);
static_assert(Slot::center == 10);
static_assert(4 * Slot::center == 42);
constexpr int test() {
    Slot s = Slot::center;
    auto& a = s -= 1;
    return -a + 4 * s;
}
static_assert(test() == 140);
int main() {
    return test();
}
