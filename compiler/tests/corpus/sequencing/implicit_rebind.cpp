struct R {
    int* p;
    R(int& v) : p(&v) {}
};
int main() {
    int x = 2, y = 5;
    R a(x);
    a = y;
    *a.p = 3;
    return y;
}
