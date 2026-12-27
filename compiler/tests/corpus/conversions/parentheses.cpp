using U = unsigned;
template <class T> int twice(T x) {
    return (T(2) * x);
}

int main() {
    U x = 2;
    U* p = &x;
    int a = (U(1) << 3);
    int b = (U(*p) + 3);
    int c = (int{7} * 2);
    int d = (decltype(x)(3) * 5);
    return a + b + c + d + twice(7);
}
