#include <array>
#include <functional>
#include <tuple>

struct Budget {
    int available;
    int spend(int n) {
        available -= n;
        return available;
    }
};
struct Order {
    int cost;
    Order(int amount, int times) : cost(amount * times) {}
};

int main() {
    Budget pool{20};
    std::array<int, 2> amounts{3, 4};
    auto current = std::make_from_tuple<Order>(amounts);
    std::apply(&Budget::available, std::tie(pool)) += 1;
    int first = std::apply(&Budget::spend, std::pair{&pool, current.cost});
    auto next = std::tuple{std::ref(pool), 3};
    int second = std::apply(&Budget::spend, next);
    return first * 10 + second;
}
