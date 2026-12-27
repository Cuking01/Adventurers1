int table[4096] = {13, 9};
int mark(int i) { return ++table[i]; }

int main() {
    static const char text[512] = "test";
    int n = mark(0);
    return table[4095] + n * 1000 + table[1] * 100 + mark(3117) + text[1] + text[100];
}
