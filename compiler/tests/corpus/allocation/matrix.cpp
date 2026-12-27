#include <new>
int table(int rows) {
    auto data = new int[rows][4]{};
    for (int i = 0; i < rows; ++i)
        data[i][2] += 10 * i + 3;
    int x = data[1][2] + data[3][2] + data[2][1];
    delete[] data;
    return x;
}
int main() { return table(5); }
