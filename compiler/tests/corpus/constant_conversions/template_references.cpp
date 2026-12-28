struct Counter {
    int value;
    template <class T> constexpr operator T&() & { return value; }
    template <class T> constexpr operator T*() & { return &value; }
};
struct Slot {
    int* ptr;
    template <class T> constexpr operator T() const { return T(*ptr); }
};
constexpr int check() {
    Counter counter{5};
    int& a = counter;
    ++a;
    int* p = counter;
    *p += 2;
    int& b = counter.operator int&();
    b += 4;
    const int& c = counter;
    Slot slot{p};
    int& r = slot.operator int&();
    r += 3;
    return c + *counter.operator int*();
}
static_assert(check() == 30);
int main() {
    return check();
}
