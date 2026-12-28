template <class T> struct Choice {
    template <class U> struct Entry;
};
template <> struct Choice<double> {
    int n;
};
template <class T> struct Choice<T*> {
    int n;
};
Choice<double> fixed{8};
Choice<int*> pointer{3};
template <class V> template <class W> struct Choice<V>::Entry {
    V a;
    W b;
};
int main() {
    Choice<int>::Entry<bool> normal{7, true};
    return fixed.n + pointer.n + normal.a + normal.b;
}
