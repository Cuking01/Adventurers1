#include <expected>

std::expected<void, int> consume(int& stock, int cost) {
    if (cost > stock) return std::unexpected<int>(cost - stock);
    stock -= cost;
    return {};
}

int main() {
    int stock = 30;
    const auto paid = consume(stock, 20);
    if (!paid || stock != 10) return -1;
    paid.value();
    auto debt = consume(stock, 16);
    if (debt || debt.error() != 6 || stock != 10) return -2;
    auto copy = debt;
    debt.error() += 3;
    if (copy.error() != 6) return -3;
    copy.emplace();
    if (!copy.has_value()) return -4;
    *copy;
    copy = debt;
    debt = paid;
    if (!debt || copy || copy.error() != 9) return -5;
    debt = std::unexpected<int>(4);
    return stock * 100 + debt.error() * 10 + copy.error();
}
