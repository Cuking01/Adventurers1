int initial(int x) { return x * 7; }
template<int N>
struct Choice {
    inline static int seed = initial(N);
    static int take() { return ++seed; }
};

template<int N>
int read() { return Choice<N>::take(); }

int main() {
    int a = read<2>();
    int b = read<3>();
    return 10000 * a + 100 * b + read<2>();
}
