#include <utility>
struct Gate {
    int n;
    constexpr Gate(int x) : n(x) {}
    Gate(const Gate&) = default;
    Gate(Gate&&) = delete;
    Gate& operator=(const Gate&) = default;
    Gate& operator=(Gate&&) = delete;
};
struct Envelope {
    Gate gate;
    constexpr Envelope(int x) : gate(x) {}
    template <class U> constexpr Envelope(U&&) : gate(41) {}
    template <class U> constexpr Envelope& operator=(U&&) {
        gate.n = 23;
        return *this;
    }
};
constexpr int score() {
    Envelope a{6};
    Envelope b = std::move(a);
    Envelope c{0};
    c = std::move(b);
    return b.gate.n * 100 + c.gate.n;
}
static_assert(score() == 4123);
int main() {
    return score();
}
