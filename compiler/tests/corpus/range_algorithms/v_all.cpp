#include <ranges>
#include <vector>
int main() {
    int a[] = {2, 3, 5};
    auto v = std::views::all(a);
    v.front() = 7;
    if (a[0] != 7 || v.size() != 3 || v.data() != a) return -1;
    auto one = std::views::single(9);
    auto none = std::views::empty<int>;
    auto b = std::views::all(std::vector<int>{2, 8});
    return v[2] + one.front() + b.front() + none.size();
}
