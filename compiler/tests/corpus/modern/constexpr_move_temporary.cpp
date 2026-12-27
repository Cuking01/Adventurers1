#include <utility>
struct Count {
    int n;
};
constexpr int run() {
    auto&& a = Count{3};
    int&& b = 4;
    const int& c = static_cast<const int&>(5);
    auto&& named = b;
    ++named;
    a.n += 1;
    return 100 * a.n + 10 * b + c;
}
static_assert(run() == 455);
int main() {
    return run();
}
