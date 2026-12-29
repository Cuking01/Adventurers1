struct Pair { int first, second; };

constexpr int check(int n) {
    int x = 1;
    int* a = &x;
    int* b = &n;
    int** pointer = &a;
    const int* const* const& view = pointer;
    Pair data{1, n};
    int Pair::* key = &Pair::first;
    const int Pair::* const& selected = key;
    pointer = &b;
    key = &Pair::second;
    return **view + data.*selected;
}
static_assert(check(12) == 24);
int main() { return check(21); }
