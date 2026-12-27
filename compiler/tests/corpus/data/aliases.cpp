int bump(int* a, int* b) {
    *a += 3;
    int before = *b;
    *b *= 2;
    return *a - before;
}

int main() {
    int x = 5;
    int y = 4;
    int p = bump(&x, &y);
    int q = bump(&x, &x);
    return x + y * 100 + p * 1000 + q * 10000;
}
