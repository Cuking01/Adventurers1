#include <numeric>

int main() {
    int amounts[] = {2, 3, 4, 5};
    int* end = amounts + 4;
    if (std::partial_sum(end, end, end) != end) return -1;
    if (std::partial_sum(amounts, end, amounts) != end) return -2;
    if (amounts[0] != 2 || amounts[1] != 5 || amounts[2] != 9 || amounts[3] != 14) return -3;
    if (std::adjacent_difference(amounts, amounts, end) != end) return -4;
    if (std::adjacent_difference(amounts, end, amounts) != end) return -5;
    return amounts[0] * 1000 + amounts[1] * 100 + amounts[2] * 10 + amounts[3];
}
