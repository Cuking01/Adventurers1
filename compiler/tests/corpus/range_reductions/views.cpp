#include <algorithm>
#include <numeric>
#include <ranges>

struct End {
    int* stop;
    bool operator==(int* p) const { return stop == p; }
    bool operator!=(int* p) const { return stop != p; }
};
bool operator==(int* p, End s) { return s == p; }
bool operator!=(int* p, End s) { return s != p; }

int main() {
    int data[8]{};
    auto next = std::ranges::iota(data, End{data + 8}, 1);
    if (next.out != data + 8 || next.value != 9) return -1;
    int calls = 0;
    auto sum = [&calls](int a, int b) { ++calls; return a + b; };
    auto r = std::ranges::fold_right_last(data, End{data + 8}, sum);
    if (!r || *r != 36 || calls != 7) return -2;
    auto even = data | std::views::filter([](int x) { return x % 2 == 0; })
                     | std::views::transform([](int x) { return x * 2; });
    auto total = std::ranges::fold_left_first(even, sum);
    if (!total || *total != 40 || calls != 10) return -3;
    auto unchanged = std::ranges::fold_left(data, End{data}, 2, sum);
    if (calls != 10) return -4;
    return unchanged + *total;
}
