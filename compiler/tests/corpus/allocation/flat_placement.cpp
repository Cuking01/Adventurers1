#include <new>
int main() {
    int buffer[6] = {};
    using Row = int[2];
    auto p = new (buffer) Row[3]{4, 7, {3}, 1, 5};
    return p[0][1] * 100 + p[1][0] * 10 + p[1][1] + p[2][1];
}
