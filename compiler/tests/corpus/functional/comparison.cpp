#include <functional>

int main() {
    double threshold = 3.5;
    std::less<> less;
    std::greater<> greater;
    std::equal_to<int> same_integer;
    return less(3, threshold) + 2 * greater(threshold, 3) +
           4 * same_integer(threshold, 3) + 8 * std::not_equal_to<>{}(threshold, 3) +
           16 * std::greater_equal<>{}(threshold, threshold) + 32 * std::less_equal<int>{}(4, 4);
}
