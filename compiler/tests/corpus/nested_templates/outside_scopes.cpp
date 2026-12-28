namespace policy {
struct Registry {
    struct Row {
        static constexpr int base = 5;
        template <class T> struct Point;
    };
};
template <class T> struct Registry::Row::Point {
    T bonus;
    constexpr int read() const { return base + int(bonus); }
};
} // namespace policy
template <> struct policy::Registry::Row::Point<int> {
    int total;
    constexpr int read() const { return base * total; }
};
constexpr policy::Registry::Row::Point<int> value{4};
static_assert(value.read() == 20);
int main() {
    policy::Registry::Row::Point<double> point{6.0};
    return point.read() + value.read();
}
