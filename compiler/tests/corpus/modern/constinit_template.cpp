template <int N> int eval(int x) {
    static constinit auto count = N;
    count += x;
    return count;
}
extern constinit int initial;
constinit int initial = 8;
int main() {
    int first = eval<1>(initial);
    int second = eval<2>(initial);
    return first * 100 + second * 10 + eval<1>(2);
}
