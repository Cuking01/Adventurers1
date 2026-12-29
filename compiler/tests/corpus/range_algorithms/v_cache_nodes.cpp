#include <ranges>
#include <set>

struct Check {
    int* calls;
    bool operator()(int x) const { ++*calls; return x < 4; }
};

int main() {
    int count = 0;
    std::set<int> values{1, 2, 3, 4, 5};
    auto tail = values | std::views::drop_while(Check{&count});
    if (*tail.begin() != 4 || count != 4) return -1;
    if (*tail.begin() != 4 || count != 4) return -2;
    auto small = values | std::views::reverse | std::views::filter(Check{&count});
    if (*small.begin() != 3 || count != 7) return -3;
    if (*small.begin() != 3 || count != 7) return -4;
    return 42;
}
