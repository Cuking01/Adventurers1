template<class T> struct View {
    T* p;
    unsigned size;
    template<unsigned N> View(T (&input)[N]) : p(input), size(N) {}
    template<class U> View(const View<U>& other) : p(other.p), size(other.size) {}
};
int sum(View<const int> x) {
    int total = 0;
    for (unsigned i = 0; i < x.size; ++i) total += x.p[i];
    return total;
}
int main() {
    int data[] = {3,5,8};
    View<int> v(data);
    return sum(v) + sum(data);
}
