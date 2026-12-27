#include <algorithm>

int main() {
    int data[] = {6, -1, 7, -1, 4, 2};
    std::sort(data, data + 6);
    if (data[0] != -1 || data[1] != -1 || data[2] != 2 ||
        data[3] != 4 || data[4] != 6 || data[5] != 7) return -1;
    std::sort(data + 6, data + 6);
    std::sort(data, data + 1);
    int direction = -1;
    std::sort(data + 1, data + 5, [direction](int a, int b) {
        return direction * a < direction * b;
    });
    if (data[0] != -1 || data[4] != -1 || data[5] != 7) return -2;
    return data[1] * 100 + data[2] * 10 + data[3];
}
