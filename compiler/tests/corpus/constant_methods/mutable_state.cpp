struct Meter {
    mutable int next;
    int base;
    constexpr int advance() const { return ++next + base; }
};
struct Deck {
    Meter cards[2];
    mutable int order[2];
};
constexpr int play() {
    const Deck d{{{1, 10}, {2, 20}}, {0, 1}};
    const auto& [value, cost] = d.cards[0];
    ++value;
    auto copy = d;
    ++copy.order[0];
    return d.cards[0].advance() + copy.cards[1].advance() + d.order[0] + copy.order[0] + cost;
}
static_assert(play() == 47);
constexpr Deck choices{{{1, 10}, {4, 20}}, {0, 1}};
constexpr auto& cached = choices.cards[0].next;
constexpr int* counter = &choices.cards[1].next;
static_assert(&cached == &choices.cards[0].next && choices.cards[1].base == 20);
static_assert(counter != &cached);

int main() {
    cached = 3;
    *counter += cached;
    int first = choices.cards[choices.order[0]].advance();
    choices.order[0] = 1;
    int second = choices.cards[choices.order[0]].advance();
    return play() + first + second + cached + *counter;
}
