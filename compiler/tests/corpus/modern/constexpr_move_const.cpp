#include <utility>
struct Choice {
    int value;
};
constexpr int choose(Choice& x) {
    return x.value + 1;
}
constexpr int choose(Choice&& x) {
    return x.value + 2;
}
constexpr int choose(const Choice& x) {
    return x.value + 3;
}
constexpr int choose(const Choice&& x) {
    return x.value + 4;
}
constexpr Choice ready{3};
constexpr int run() {
    Choice local{1};
    const Choice& fixed = local;
    return choose(local) * 1000 + choose(std::move(local)) * 100 + choose(fixed) * 10 +
           choose(std::move(fixed));
}
static_assert(choose(std::move(ready)) == 7);
static_assert(run() == 2345);
int main() {
    return run();
}
