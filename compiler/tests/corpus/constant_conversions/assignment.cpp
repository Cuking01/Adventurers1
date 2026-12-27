struct Cursor {
    int n;
    constexpr operator int() { return ++n; }
};

constexpr int prepare() {
    Cursor cursor{1};
    int table[5] = {};
    table[++cursor.n] = cursor;
    return 100 * cursor.n + 10 * table[2] + table[3];
}

static_assert(prepare() == 302);
int main() {
    return prepare();
}
