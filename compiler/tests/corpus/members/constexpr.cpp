class Cost {
    int value;
    friend constexpr int read(const Cost& c) { return c.value; }
public:
    constexpr explicit Cost(int x);
    constexpr int doubled() const;
};
constexpr Cost::Cost(int x) : value(x) {}
constexpr int Cost::doubled() const { return 2 * value; }
constexpr Cost fixed(12);
static_assert(fixed.doubled() == 24);
static_assert(read(fixed) == 12);
int main() {
    Cost v(7);
    return fixed.doubled() + read(v);
}
