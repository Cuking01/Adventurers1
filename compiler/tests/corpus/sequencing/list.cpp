int order = 0;

int mark(int id) {
    order = order * 10 + id;
    return order;
}

template<class T>
struct Span {
    T first;
    T last;
    Span(T left, T right) : first(left), last(right) { mark(3); }
};

int main() {
    Span<int> span{mark(1), mark(2)};
    if (span.first != 1 || span.last != 12) return -1;
    return order;
}
