#include <utility>
int pick(int& x) {
    return ++x;
}
int pick(int&& x) {
    return x * 2;
}
int main() {
    auto sum = []<typename... T>(T&&... args) { return (0 + ... + pick(std::forward<T>(args))); };
    int a = 3, b = 6;
    int total = sum(a, 4, b);
    return total * 10 + a + b + sum();
}
