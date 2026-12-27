struct Pair {
    int a, b;
    operator int&() { return a; }
    operator const int&() const { return b; }
};
void bump(int& value) { value += 6; }
int read(const int& value) { return value; }
int main() {
    Pair p{2, 5};
    const Pair& q = p;
    int& a = p;
    a += 3;
    bump(p);
    const int& b = q;
    p.b++;
    int k = p;
    return read(p) + read(q) + a + b + k;
}
