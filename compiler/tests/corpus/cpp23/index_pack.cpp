struct Matrix {
    int values[2][3];
    constexpr int& operator[](int row, int col) { return values[row][col]; }
    constexpr int operator[]() const { return 12; }
};
template <class... I> constexpr int read(Matrix& m, I... indices) {
    return m[indices...];
}
constexpr int check() {
    Matrix data{{{3, 5, 7}, {13, 17, 19}}};
    auto& cell = data[1, 2];
    cell = data[0, 2] + data[1, 0];
    return read(data) + read(data, 1, 2);
}
static_assert(check() == 32);
int main() {
    return check();
}
