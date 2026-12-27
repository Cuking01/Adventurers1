#include <initializer_list>
#if defined(__ADVCC__) && REJECT_CASE == 20
#define ADVCC_HEAP_CELLS 64
#include <new>
#endif

#if REJECT_CASE == 1
int a{1.0};
#elif REJECT_CASE == 2
unsigned a{-1};
#elif REJECT_CASE == 3
double a{9007199254740993LL};
#elif REJECT_CASE == 4
bool a{2};
#elif REJECT_CASE == 5
int n;
bool a{&n};
#elif REJECT_CASE == 6
int a[]{1, 2.5};
#elif REJECT_CASE == 7
struct Data {
    int n;
};
Data data = {1.5};
#elif REJECT_CASE == 8
struct Amount {
    Amount(int) {}
};
Amount data{3.5};
#elif REJECT_CASE == 9
struct Amount {
    constexpr Amount(unsigned) {}
};
constexpr Amount data{-1};
#elif REJECT_CASE == 10
int read() {
    return {1.5};
}
#elif REJECT_CASE == 11
int cast(int n) {
    return n;
}
int value = cast({2.5});
#elif REJECT_CASE == 12
int read() {
    int a = 0;
    a = {4.25};
    return a;
}
#elif REJECT_CASE == 13
int read() {
    return int{1.5};
}
#elif REJECT_CASE == 14
constexpr int a{1.5};
#elif REJECT_CASE == 15
constexpr unsigned a[] = {0, -1};
#elif REJECT_CASE == 16
int read() {
    const int& a{1.5};
    return a;
}
#elif REJECT_CASE == 17
struct Price {
    operator double() const { return 1.5; }
};
int read() {
    int a{Price{}};
    return a;
}
#elif REJECT_CASE == 18
struct Price {
    int amount;
    Price(double v) : amount{v} {}
};
#elif REJECT_CASE == 19
const int n = 1;
int read() {
    int n = 1;
    double d{n};
    return int(d);
}
#elif REJECT_CASE == 20
int read() {
    auto p = new int{1.5};
    delete p;
    return 0;
}
#elif REJECT_CASE == 21
int read(bool n) {
    double amount{n};
    return int(amount);
}
#elif REJECT_CASE == 22
enum class Cost : unsigned { none };
Cost n{-1};
#elif REJECT_CASE == 23
int consume(std::initializer_list<int> items) {
    return int(items.size());
}
int value = consume({1, 2.5});
#elif REJECT_CASE == 24
double read(int amount) {
    return {amount};
}
#elif REJECT_CASE == 25
int read(int n) {
    unsigned amount{n};
    return int(amount);
}
#elif REJECT_CASE == 26
int read(unsigned n) {
    int amount{n};
    return amount;
}
#elif REJECT_CASE == 27
constexpr bool flag{0.0};
#elif REJECT_CASE == 28
struct Price {
    int amount;
};
int read() {
    Price p{0};
    p.amount = {5.25};
    return p.amount;
}
#elif REJECT_CASE == 29
int read() {
    int a[2][1] = {{3}, {3.5}};
    return a[1][0];
}
#elif REJECT_CASE == 30
double value{0xfffffffffffffffdULL};
#endif

int main() {
    return 5;
}
