int triple(int i) { return i * 3; }

namespace flags {
struct Enabled {
    int value;
    explicit operator bool() const { return value != 0; }
};
}

int main() {
    int total = 0, n = 2;
    int* p = &n;
    if (bool(*p)) total += *p;
    if (int (*fn)(int) = triple) total += fn(n);
    if (int (value) = n + 1) total *= value;
    if (flags::Enabled{n}) ++total;
    return total;
}
