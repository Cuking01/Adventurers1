struct Store {
    int items[5];
    int& operator[](int& index, int offset) { return items[index++ + offset]; }
};
int main() {
    Store s{{3, 2, 1, 4, 5}};
    int i = 1;
    s[i, 2] *= 3;
    int j = 0;
    int k = s.items[(++j, 3)];
    return i * 10 + j * 100 + k;
}
