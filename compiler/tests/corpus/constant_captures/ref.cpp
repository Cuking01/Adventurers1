#include <functional>

constexpr int run() {
    int n = 5;
    auto wrapped = std::ref(n);
    auto inc = [wrapped] { ++wrapped.get(); };
    auto read = [ref = std::cref(n)] { return ref.get(); };
    inc();
    inc();
    return read();
}
static_assert(run() == 7);
int main() {
    return run();
}
