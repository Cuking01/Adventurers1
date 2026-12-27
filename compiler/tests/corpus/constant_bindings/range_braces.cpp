#include <initializer_list>
struct Hit {
    int power;
    int times;
};
constexpr int run(int n) {
    int total = 0;
    for (const auto& [power, times] : {Hit{3, n}, Hit{4, 2}})
        total += power * times;
    return total;
}
static_assert(run(4) == 20);
int main() {
    return run(5);
}
