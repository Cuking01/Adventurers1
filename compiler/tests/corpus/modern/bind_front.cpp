#include <functional>

int pack(int a, int b, int c) {
    return 100 * a + 10 * b + c;
}
int main() {
    int high = 2;
    auto no_args = std::bind_front(pack);
    auto lead = std::bind_front(pack, high, 3);
    auto all = std::bind_front(pack, 3, 5, 1);
    high = 8;
    return lead(4) + all() + no_args(1, 2, 3) + high;
}
