#include <algorithm>

struct Item { int id, count; };
int main() {
    Item input[] = {{1, 2}, {2, 0}, {3, 1}, {4, 0}};
    Item output[4]{};
    auto r = std::ranges::replace_copy(input, output, 0, Item{5, 6}, &Item::count);
    if (r.in != input + 4 || r.out != output + 4) return -1;
    if (output[1].id != 5 || output[2].id != 3 || output[3].count != 6 || input[1].count != 0) return -2;
    int count = 0;
    auto match = [&count](int id) { ++count; return id > 2; };
    auto t = std::ranges::replace_copy_if(input, input + 4, output, match, Item{7, 3}, &Item::id);
    if (count != 4 || t.in != input + 4 || output[2].id != 7 || output[1].id != 2) return -3;
    int a[] = {1, 2, 1, 3}, out[4]{};
    auto w = std::ranges::replace_copy(a, a + 4, out, 1, 8);
    if (w.out != out + 4 || out[0] != 8 || out[1] != 2 || out[2] != 8) return -4;
    auto x = std::ranges::replace_copy_if(a, out, [](int n) { return n < 2; }, 5);
    return x.in == a + 4 ? out[0] + out[2] : -5;
}
