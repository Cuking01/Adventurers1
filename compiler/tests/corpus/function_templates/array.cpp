template <class T, int N>
int swapEnds(T (&data)[N]) {
    T saved = data[0];
    data[0] = data[N - 1];
    data[N - 1] = saved;
    return N;
}

int main() {
    int a[] = {3, 4, 8};
    double b[] = {1.5, 2.5};
    int n = swapEnds(a);
    int m = swapEnds(b);
    return n * 1000 + m * 100 + a[0] * 10 + int(2 * b[1]);
}
