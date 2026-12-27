#include <array>
#include <span>
#include <type_traits>
int main() {
    int values[3] = {2, 3, 4};
    std::span a{values};
    std::span b(values + 1, 2);
    std::span end(values, values + 3);
    std::array ids{3, 7, 2, 5};
    std::span entries{ids};
    const std::array fixed{11, 17};
    std::span frozen{fixed};
    entries[0] += a[0] + b[1];
    return ids[0] + end[2] + frozen.back() + a.size() * 100;
}
