#include <algorithm>
#include <functional>
#include <numeric>

int main() {
    int values[] = {1, 3, 4};
    int extra[] = {4, 2, 1};
    int products[3]{};
    std::transform(values, values + 3, extra, products, std::multiplies<>{});
    int sum = std::accumulate(products, products + 3, 0, std::plus<int>{});
    return sum * 10 + std::inner_product(values, values + 3, extra, 0, std::plus<>{}, std::minus<>{});
}
