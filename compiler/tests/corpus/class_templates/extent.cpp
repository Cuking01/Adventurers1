template <class T, int N>
struct Window {
    T data[N];

    T push(T next) {
        T oldest = data[0];
        for (int i = 1; i < N; ++i) data[i - 1] = data[i];
        data[N - 1] = next;
        return oldest;
    }
};

int main() {
    Window<int, 1> single{{3}};
    Window<int, 3> history{{4, 5, 6}};
    int first = single.push(7);
    int second = history.push(8);
    return first * 1000 + second * 100 + single.data[0] * 10 + history.data[0] + history.data[2];
}
