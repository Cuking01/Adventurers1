#include <numeric>

int append(int prefix, int digit) { return prefix * 10 + digit; }

int main() {
    int data[] = {1, 0, 0, 0, 5};
    std::iota(data + 1, data + 4, 2);
    std::iota(data, data, 9);
    if (std::accumulate(data, data, 17) != 17) return -1;
    int sum = std::accumulate(data, data + 5, 3);
    int digits = std::accumulate(data + 1, data + 4, 0, append);
    return sum * 1000 + digits;
}
