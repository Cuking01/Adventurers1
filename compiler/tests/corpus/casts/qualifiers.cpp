constexpr int update(int value) {
    int x = value;
    const int& view = x;
    int& alias = const_cast<int&>(view);
    alias += 3;
    const int* ptr = &view;
    int* writable = const_cast<int*>(ptr);
    *writable *= 2;
    return x;
}
static_assert(update(5) == 16);
int main() {
    return update(12);
}
