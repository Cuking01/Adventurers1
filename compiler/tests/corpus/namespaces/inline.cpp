namespace town {
inline namespace v1 {
struct Ticket {
    int n;
};
constexpr int price(Ticket t) {
    return t.n;
}
} // namespace v1
constexpr int price(int n) {
    return n * 10;
}
} // namespace town
namespace town::v1 {
constexpr Ticket issue(int n) {
    return {n};
}
} // namespace town::v1
static_assert(town::price(town::issue(7)) == 7);
int main() {
    town::Ticket a{5};
    town::v1::Ticket b = town::issue(3);
    return town::price(a) + town::price(b.n);
}
