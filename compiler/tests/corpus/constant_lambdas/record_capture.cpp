struct Limits {
    int perTurn;
    int total;
};
constexpr auto discount(Limits limit) {
    return [limit](int turns) {
        int cost = turns * limit.perTurn;
        return cost < limit.total ? cost : limit.total;
    };
}
constexpr auto price = discount(Limits{4, 15});
static_assert(price(3) == 12);
int main() {
    return price(4) + discount(Limits{2, 10})(6);
}
