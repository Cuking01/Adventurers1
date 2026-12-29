#include <algorithm>
struct Slot { int score; };
struct Sum {
    int total;
    void operator()(int& v) { total += v; ++v; }
};
int main() {
    Slot a[] = {{2}, {7}, {9}};
    auto r = std::ranges::for_each(a, Sum{0}, &Slot::score);
    if (r.in != a + 3 || r.fun.total != 18) return -1;
    auto s = std::ranges::for_each_n(a, 2, Sum{0}, &Slot::score);
    if (s.in != a + 2 || s.fun.total != 11) return -2;
    Slot b[3]{};
    auto over = [](int n) { return n > 5; };
    auto c = std::ranges::copy_if(a, b, over, &Slot::score);
    if (c.in != a + 3 || c.out != b + 2) return -3;
    int values[] = {1, 3, 8}, hits[3]{};
    auto k = std::ranges::copy_if(values, values + 3, hits, over);
    if (k.out != hits + 1) return -4;
    return b[0].score + b[1].score + hits[0];
}
