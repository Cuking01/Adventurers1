union Buffer {
    int row[40];
    int col;
};
int sum(Buffer x) {
    int s = 0;
    for (int n : x.row)
        s += n;
    x.row[5] = -1;
    return s;
}
int main() {
    Buffer a{{1, 2, 3}};
    for (int i = 3; i < 40; ++i)
        a.row[i] = 2 * i;
    Buffer b = a;
    b.row[5] = 20;
    Buffer c;
    c = b;
    return sum(c) - sum(a) + c.row[5] + a.row[5];
}
