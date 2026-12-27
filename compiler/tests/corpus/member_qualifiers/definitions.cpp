struct Event {
    constexpr int cost(int n = 2) & noexcept;
    constexpr auto cost(int n = 7) && noexcept -> int;
    constexpr int cost(int n = 9) const&;
    constexpr int label() const;
    static constexpr int cost(int n, int scale) { return n * scale; }
};

constexpr int Event::cost(int n) const& {
    return n + 30;
}
constexpr auto Event::cost(int n) && noexcept -> int {
    return n + 20;
}
constexpr int Event::cost(int n) & noexcept {
    return n + 10;
}
constexpr int Event::label() const {
    return 5;
}

constexpr int read() {
    Event e{};
    const Event c{};
    return e.cost() + Event{}.cost() + c.cost() + static_cast<const Event&&>(c).cost(4) + Event{}.label() +
           e.cost(2, 3);
}

static_assert(read() == 123);
int main() {
    return read();
}
