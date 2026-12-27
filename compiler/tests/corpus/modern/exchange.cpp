#include <utility>
constexpr int use(int n) {
    int previous = std::exchange(n, 2);
    return previous * 10 + std::as_const(n);
}
static_assert(use(7) == 72);

struct Target {
    int slot;
    explicit Target(int n) : slot(n) {}
    Target(const Target&) = delete;
    Target& operator=(const Target&) = delete;
    Target(Target&& t) : slot(std::exchange(t.slot, -1)) {}
    Target& operator=(Target&& t) {
        slot = std::exchange(t.slot, -1);
        return *this;
    }
    int read() { return 0; }
    int read() const { return slot; }
};
int main() {
    Target current(2), next(4);
    auto previous = std::exchange(current, std::move(next));
    return std::as_const(current).read() * 100 + previous.slot * 10 + next.slot;
}
