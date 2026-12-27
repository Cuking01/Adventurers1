struct Matrix {
    int data[6];
    constexpr int& operator[](int i, int j) { return data[3 * i + j]; }
    constexpr int operator[](int i, int j) const { return data[3 * i + j]; }
    int operator[]() const { return 6; }
};
constexpr Matrix table{{1, 2, 3, 4, 5, 6}};
static_assert(table[1, 1] == 5);
int main() {
    Matrix m = table;
    m[0, 2] += m[1, 0];
    return m[0, 2] * 10 + m[];
}
