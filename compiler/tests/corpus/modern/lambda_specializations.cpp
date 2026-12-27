int main() {
    auto times = []<class T>(T x) { return x * 3; };
    int (*ip)(int) = times;
    double (*dp)(double) = times;
    auto bump = []<int N>(int a) { return a + N; };
    return ip(3) + int(dp(4.5)) + bump.operator()<1>(1) + bump.operator()<7>(1);
}
