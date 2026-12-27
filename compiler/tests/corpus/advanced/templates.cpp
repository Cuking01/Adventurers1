template <class T, int N>
struct Buffer {
    T data[N];
    T& operator[](int i) { return data[i]; }
};

template <class T, int N>
T total(Buffer<T, N>& b) {
    T sum = 0;
    for (int i = 0; i != N; ++i) sum += b[i];
    return sum;
}

int main() {
    Buffer<int, 3> b{{1, 2, 3}};
    b[2] *= 2;
    Buffer<int, 2> other{{20, 6}};
    return total(b) * 100 + total(other);
}
