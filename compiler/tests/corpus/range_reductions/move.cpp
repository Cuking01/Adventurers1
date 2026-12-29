#include <algorithm>
#include <memory>
#include <utility>

struct Update {
    std::unique_ptr<int> operator()(std::unique_ptr<int> p, int value) const {
        *p += value;
        return p;
    }
};
int main() {
    int values[] = {5, 2, 4};
    auto seed = std::make_unique<int>(31);
    auto address = seed.get();
    auto sum = std::ranges::fold_left(values, std::move(seed), Update{});
    if (seed || sum.get() != address) return -1;
    return *sum;
}
