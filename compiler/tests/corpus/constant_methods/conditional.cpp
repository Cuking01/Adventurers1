struct X {
    int x;
    constexpr int& ref() & { return x; }
    constexpr int result() const { return x + 1; }
    constexpr int twice() const { return x * 2; }
};
using Rule = int (X::*)() const;
constexpr Rule lookup(int key) {
    return key == 1 ? &X::result : key == 2 ? &X::twice : nullptr;
}
constexpr int sum(bool check) {
    X unit{5};
    auto f = &X::ref;
    (unit.*f)() += 1;
    int result = 0;
    for (int i = 0; i < 3; ++i) {
        auto p = lookup(i);
        if (check ? p != nullptr : i > 0) result += (unit.*p)();
    }
    return result;
}
// GCC 13 with UBSan rejects a non-null member pointer test during constant evaluation.
static_assert(sum(false) == 19);
int main() {
    return sum(true);
}
