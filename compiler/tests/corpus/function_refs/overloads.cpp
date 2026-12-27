using Fn = int(int);
int mul(int n) {
    return n * 3;
}
double mul(double x) {
    return x * 9;
}
Fn& get() {
    return mul;
}
int call(int (&f)(int), int i) {
    return f(i);
}
template <class T> T square(T n) {
    return n * n;
}
int main() {
    Fn& f = mul;
    Fn& g = square;
    return call(mul, 7) + get()(8) + f(9) + g(10);
}
