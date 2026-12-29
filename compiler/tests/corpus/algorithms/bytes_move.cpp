#include <cstring>

int main() {
    int input[] = {1,2,3,4,5,6};
    int data[6]{};
    if (std::memcpy(data, input, sizeof(data)) != data) return -1;
    if (std::memcmp(data, input, sizeof(data))) return -2;
    if (std::memmove(data + 1, data, 5 * sizeof(int)) != data + 1) return -3;
    for (int i = 1; i < 6; ++i) if (data[i] != i) return -4;
    std::memmove(data, data + 1, 4 * sizeof(int));
    if (std::memcmp(data, input, 4 * sizeof(int))) return -5;
    if (std::memmove(data, data, sizeof(data)) != data) return -6;
    std::memset(data + 1, 0, 2 * sizeof(int));
    int expected[] = {1, 0, 0, 4, 4, 5};
    if (std::memcmp(data, expected, sizeof(data))) return -7;
    return data[0] + data[3] + data[5];
}
