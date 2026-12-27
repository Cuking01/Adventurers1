template<class T> inline constexpr int limit = 5;
constexpr int steps[] = {2, 5, 4};
const int* address() { return &limit<int>; }
const int& element() { return steps[1]; }
int main() {
    const int& a = limit<int>;
    const int& b = limit<double>;
    if (&a != address() || &a == &b) return -1;
    if (&element() != &steps[1]) return -2;
    return a + b + element();
}
