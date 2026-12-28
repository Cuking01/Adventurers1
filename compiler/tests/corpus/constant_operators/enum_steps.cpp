namespace color {
enum class Phase { dawn, day, night };
constexpr Phase& operator++(Phase& p) {
    p = p == Phase::night ? Phase::dawn : Phase(int(p) + 1);
    return p;
}
constexpr Phase operator++(Phase& p, int) {
    auto original = p;
    ++p;
    return original;
}
constexpr int operator+(Phase p, int n) {
    return int(p) * 10 + n;
}
enum Slot { first = 1, last = 5 };
} // namespace color
constexpr int run() {
    auto p = color::Phase::day;
    auto old = p++;
    auto& ref = ++p;
    if (ref != color::Phase::dawn) return -1;
    ++ref;
    return (old + 5) + (p + 3) + (color::first + color::last);
}
static_assert(run() == 34);
int main() {
    return run();
}
