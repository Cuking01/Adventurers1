template <class T, int N> struct Buffer {
    T last;
    Buffer(const T (&values)[N]) : last(values[N - 1]) {}
};
template <class T> struct Sample {
    T first;
    int weight;
    Sample(T x, int n = 3) : first(x), weight(n) {}
};
int main() {
    int values[3] = {2, 3, 7};
    Buffer data(values);
    Sample s{data.last};
    Sample heavy{2, 5};
    return s.first * s.weight + heavy.first * heavy.weight;
}
