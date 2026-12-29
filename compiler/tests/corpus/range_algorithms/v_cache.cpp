#include <ranges>
#include <utility>

struct Check {
    int* calls;
    bool operator()(int x) const { ++*calls; return x < 4; }
};
int main() {
    int calls = 0;
    int a[]{1, 2, 3, 4, 5};
    auto drop = a | std::views::drop_while(Check{&calls});
    if (*drop.begin() != 4 || calls != 4) return -1;
    if (*drop.begin() != 4 || calls != 4) return -2;
    int reversed[]{7, 6, 5, 2, 1};
    auto match = reversed | std::views::filter(Check{&calls});
    if (*match.begin() != 2 || calls != 8) return -3;
    if (*match.begin() != 2 || calls != 8) return -4;
    auto single = std::views::single(9) | std::views::drop_while(Check{&calls});
    auto p = single.begin();
    auto copy = single;
    if (copy.begin() == p) return -5;
    auto moved = std::move(copy);
    *moved.begin() = 42;
    if (*p != 9) return -6;
    return *moved.begin();
}
