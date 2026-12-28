namespace team {
template <class I> struct Position {
    I slot;
    constexpr Position operator-(int offset) const { return {slot - offset}; }
};
template <class I, class J> constexpr int operator-(const Position<I>& x, const Position<J>& y) {
    return x.slot - y.slot;
}
} // namespace team
constexpr int distance() {
    team::Position<int> a{12};
    team::Position<unsigned> b{5};
    return (a - 2) - b;
}
static_assert(distance() == 5);
int main() {
    return distance();
}
