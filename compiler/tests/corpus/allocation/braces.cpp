#include <new>
struct Fact {
    int x;
    Fact(int v) : x(v) {}
};
int main() {
    Fact* values = new Fact[3]{{5}, {7}, {9}};
    int sum = values[0].x + values[1].x + values[2].x;
    delete[] values;
    return sum;
}
