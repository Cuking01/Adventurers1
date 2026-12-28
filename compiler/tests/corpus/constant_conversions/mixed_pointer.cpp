struct Slot {
    int* value;
    constexpr operator int*() const { return value; }
};
constexpr int check(bool take) {
    int rows[]{4, 6};
    Slot p{rows};
    int* q = rows + 1;
    auto first = take ? p : q;
    auto second = take ? q : p;
    auto nullable = take ? p : static_cast<int*>(nullptr);
    *first += 10;
    *second -= 2;
    return rows[0] * 100 + rows[1] * 10 + (nullable ? *nullable : 1);
}
static_assert(check(true) == 1454 && check(false) == 361);
int main() {
    return check(true) + check(false);
}
