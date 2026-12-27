#include <initializer_list>

struct Amount {
    double value;
    constexpr Amount(double amount) : value(amount) {}
};
constexpr int choose(unsigned value) {
    return int(value);
}
int sum(std::initializer_list<double> list) {
    double result = 0;
    for (double value : list)
        result += value;
    return int(result);
}
int main() {
    int count = 2;
    Amount item{5};
    const double& factor{12};
    return choose({3}) + int(item.value + factor) + sum({1, 2, 3.5, double(count)});
}
