#include <new>

int sum(int n) {
    int* data = new int[n]{1, 2, 3};
    int total = 0;
    for (int i = 0; i < n; ++i)
        total += data[i];
    delete[] data;
    return total;
}
int main() {
    auto* factor = new auto(9);
    auto* sizes = new int[]{2, 4, 6};
    int result = sum(8) * *factor + sizes[1];
    delete factor;
    delete[] sizes;
    return result;
}
