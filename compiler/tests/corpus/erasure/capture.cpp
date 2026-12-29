#include <functional>
struct Counter {
    int num;
    int operator()(int k) { return num += k; }
};
int main() {
    Counter c{2};
    const std::function<int(int)> f(std::ref(c));
    f(4);
    auto g = f;
    g(8);
    auto incr = [n = 5](int k) mutable { return n += k; };
    std::function<int(int)> a(incr);
    a(3);
    auto b = a;
    a(6);
    b(1);
    if (c.num != 14 || a(1) != 15 || b(1) != 10) return -1;
    return c.num;
}
