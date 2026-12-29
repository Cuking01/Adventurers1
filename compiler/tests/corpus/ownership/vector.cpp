#include <memory>
#include <utility>
#include <vector>
int n;
struct Delete {
    int m;
    Delete() = delete;
    explicit Delete(int x) : m(x) {}
    void operator()(int* x) const { n += *x * m; delete x; }
};
static_assert(!std::is_default_constructible_v<std::unique_ptr<int, Delete>>);
static_assert(!std::is_default_constructible_v<std::unique_ptr<int, void(*)(int*)>>);
int main() {
    auto x = std::make_unique_for_overwrite<int[]>(7);
    x[0] = 2;
    std::vector<std::unique_ptr<int>> many;
    for (int i = 0; i < 8; ++i) many.emplace_back(new int(i));
    {
        std::unique_ptr<int, Delete> a(many[2].release(), Delete(5));
        a.reset(new int(3));
    }
    auto y = std::make_unique_for_overwrite<int>();
    *y = x[0];
    return n + *many[7] + *y + (many[2] ? 50 : 0);
}
