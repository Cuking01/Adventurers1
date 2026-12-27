struct Slice {
    int data[4];
    int starts;
    int stops;
    int* begin() {
        ++starts;
        return data + 1;
    }
    int* end() {
        ++stops;
        return data + 3;
    }
};

Slice& select(Slice& slice, int& calls) {
    ++calls;
    return slice;
}

int main() {
    Slice slice{{1, 2, 3, 4}, 0, 0};
    int calls = 0;
    for (int& x : select(slice, calls)) x *= 2;
    return calls * 10000 + slice.starts * 1000 + slice.stops * 100
         + slice.data[0] + slice.data[1] + slice.data[2] + slice.data[3];
}
